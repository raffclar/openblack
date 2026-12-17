/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "IsleNatives.h"

#include <array>
#include <string>

namespace openblack::script::isle_natives
{

namespace
{

// The names, arguments and results come from the table of script functions in the program of Creature Isle. Each name,
// count of arguments and count of results is the same in the Mac program of Creature Isle.
constexpr auto k_Table = std::to_array<Entry>({
    {.name = "NONE", .arguments = 0, .results = 0, .baseNumber = 0, .rule = Rule::Base},                           // 000
    {.name = "SET_CAMERA_POSITION", .arguments = 3, .results = 0, .baseNumber = 1, .rule = Rule::Base},            // 001
    {.name = "SET_CAMERA_FOCUS", .arguments = 3, .results = 0, .baseNumber = 2, .rule = Rule::Base},               // 002
    {.name = "MOVE_CAMERA_POSITION", .arguments = 4, .results = 0, .baseNumber = 3, .rule = Rule::Base},           // 003
    {.name = "MOVE_CAMERA_FOCUS", .arguments = 4, .results = 0, .baseNumber = 4, .rule = Rule::Base},              // 004
    {.name = "GET_CAMERA_POSITION", .arguments = 0, .results = 3, .baseNumber = 5, .rule = Rule::Base},            // 005
    {.name = "GET_CAMERA_FOCUS", .arguments = 0, .results = 3, .baseNumber = 6, .rule = Rule::Base},               // 006
    {.name = "SPIRIT_EJECT", .arguments = 1, .results = 0, .baseNumber = 7, .rule = Rule::Base},                   // 007
    {.name = "SPIRIT_HOME", .arguments = 1, .results = 0, .baseNumber = 8, .rule = Rule::Base},                    // 008
    {.name = "SPIRIT_POINT_POS", .arguments = 5, .results = 0, .baseNumber = 9, .rule = Rule::Base},               // 009
    {.name = "SPIRIT_POINT_GAME_THING", .arguments = 3, .results = 0, .baseNumber = 10, .rule = Rule::Base},       // 010
    {.name = "GAME_THING_FIELD_OF_VIEW", .arguments = 1, .results = 1, .baseNumber = 11, .rule = Rule::Base},      // 011
    {.name = "POS_FIELD_OF_VIEW", .arguments = 3, .results = 1, .baseNumber = 12, .rule = Rule::Base},             // 012
    {.name = "RUN_TEXT", .arguments = 4, .results = 0, .baseNumber = 13, .rule = Rule::ExtraOnTop},                // 013
    {.name = "TEMP_TEXT", .arguments = 4, .results = 0, .baseNumber = 14, .rule = Rule::ExtraOnTop},               // 014
    {.name = "TEXT_READ", .arguments = 0, .results = 1, .baseNumber = 15, .rule = Rule::Base},                     // 015
    {.name = "GAME_THING_CLICKED", .arguments = 1, .results = 1, .baseNumber = 16, .rule = Rule::Base},            // 016
    {.name = "SET_SCRIPT_STATE", .arguments = 2, .results = 0, .baseNumber = 17, .rule = Rule::Base},              // 017
    {.name = "GET_PROPERTY", .arguments = 2, .results = 1, .baseNumber = 21, .rule = Rule::Base},                  // 018
    {.name = "SET_PROPERTY", .arguments = 3, .results = 0, .baseNumber = 22, .rule = Rule::Base},                  // 019
    {.name = "GET_POSITION", .arguments = 1, .results = 3, .baseNumber = 23, .rule = Rule::Base},                  // 020
    {.name = "SET_POSITION", .arguments = 4, .results = 0, .baseNumber = 24, .rule = Rule::Base},                  // 021
    {.name = "GET_DISTANCE", .arguments = 6, .results = 1, .baseNumber = 25, .rule = Rule::Base},                  // 022
    {.name = "CALL", .arguments = 6, .results = 1, .baseNumber = 26, .rule = Rule::Base},                          // 023
    {.name = "CREATE", .arguments = 5, .results = 1, .baseNumber = 27, .rule = Rule::Base},                        // 024
    {.name = "RANDOM", .arguments = 2, .results = 1, .baseNumber = 28, .rule = Rule::Base},                        // 025
    {.name = "DLL_GETTIME", .arguments = 0, .results = 1, .baseNumber = 29, .rule = Rule::Base},                   // 026
    {.name = "START_CAMERA_CONTROL", .arguments = 0, .results = 1, .baseNumber = 30, .rule = Rule::Base},          // 027
    {.name = "END_CAMERA_CONTROL", .arguments = 0, .results = 0, .baseNumber = 31, .rule = Rule::Base},            // 028
    {.name = "SET_WIDESCREEN", .arguments = 1, .results = 0, .baseNumber = 32, .rule = Rule::Base},                // 029
    {.name = "MOVE_GAME_THING", .arguments = 5, .results = 0, .baseNumber = 33, .rule = Rule::Base},               // 030
    {.name = "SET_FOCUS", .arguments = 4, .results = 0, .baseNumber = 34, .rule = Rule::Base},                     // 031
    {.name = "HAS_CAMERA_ARRIVED", .arguments = 0, .results = 1, .baseNumber = 35, .rule = Rule::Base},            // 032
    {.name = "FLOCK_CREATE", .arguments = 3, .results = 1, .baseNumber = 36, .rule = Rule::Base},                  // 033
    {.name = "FLOCK_ATTACH", .arguments = 3, .results = 1, .baseNumber = 37, .rule = Rule::Base},                  // 034
    {.name = "FLOCK_DETACH", .arguments = 2, .results = 1, .baseNumber = 38, .rule = Rule::Base},                  // 035
    {.name = "FLOCK_DISBAND", .arguments = 1, .results = 0, .baseNumber = 39, .rule = Rule::Base},                 // 036
    {.name = "ID_SIZE", .arguments = 1, .results = 1, .baseNumber = 40, .rule = Rule::Base},                       // 037
    {.name = "FLOCK_MEMBER", .arguments = 2, .results = 1, .baseNumber = 41, .rule = Rule::Base},                  // 038
    {.name = "GET_HAND_POSITION", .arguments = 0, .results = 3, .baseNumber = 42, .rule = Rule::Base},             // 039
    {.name = "PLAY_SOUND_EFFECT", .arguments = 6, .results = 0, .baseNumber = 43, .rule = Rule::Base},             // 040
    {.name = "START_MUSIC", .arguments = 2, .results = 0, .baseNumber = 44, .rule = Rule::ExtraOnTop},             // 041
    {.name = "STOP_MUSIC", .arguments = 0, .results = 0, .baseNumber = 45, .rule = Rule::Base},                    // 042
    {.name = "ATTACH_MUSIC", .arguments = 2, .results = 0, .baseNumber = 46, .rule = Rule::Base},                  // 043
    {.name = "DETACH_MUSIC", .arguments = 1, .results = 0, .baseNumber = 47, .rule = Rule::Base},                  // 044
    {.name = "OBJECT_DELETE", .arguments = 2, .results = 0, .baseNumber = 48, .rule = Rule::Base},                 // 045
    {.name = "FOCUS_FOLLOW", .arguments = 1, .results = 0, .baseNumber = 49, .rule = Rule::Base},                  // 046
    {.name = "POSITION_FOLLOW", .arguments = 1, .results = 0, .baseNumber = 50, .rule = Rule::Base},               // 047
    {.name = "CALL_NEAR", .arguments = 7, .results = 1, .baseNumber = 51, .rule = Rule::Base},                     // 048
    {.name = "SPECIAL_EFFECT_POSITION", .arguments = 5, .results = 1, .baseNumber = 52, .rule = Rule::Base},       // 049
    {.name = "SPECIAL_EFFECT_OBJECT", .arguments = 3, .results = 1, .baseNumber = 53, .rule = Rule::Base},         // 050
    {.name = "DANCE_CREATE", .arguments = 6, .results = 1, .baseNumber = 54, .rule = Rule::Base},                  // 051
    {.name = "CALL_IN", .arguments = 4, .results = 1, .baseNumber = 55, .rule = Rule::Base},                       // 052
    {.name = "CHANGE_INNER_OUTER_PROPERTIES", .arguments = 4, .results = 0, .baseNumber = 56, .rule = Rule::Base}, // 053
    {.name = "SNAPSHOT", .arguments = -1, .results = 0, .baseNumber = 57, .rule = Rule::Base},                     // 054
    {.name = "GET_ALIGNMENT", .arguments = 1, .results = 1, .baseNumber = 58, .rule = Rule::Base},                 // 055
    {.name = "SET_ALIGNMENT", .arguments = 2, .results = 0, .baseNumber = 59, .rule = Rule::Base},                 // 056
    {.name = "INFLUENCE_OBJECT", .arguments = 4, .results = 1, .baseNumber = 60, .rule = Rule::Base},              // 057
    {.name = "INFLUENCE_POSITION", .arguments = 6, .results = 1, .baseNumber = 61, .rule = Rule::Base},            // 058
    {.name = "GET_INFLUENCE", .arguments = 5, .results = 1, .baseNumber = 62, .rule = Rule::Base},                 // 059
    {.name = "SET_INTERFACE_INTERACTION", .arguments = 1, .results = 0, .baseNumber = 63, .rule = Rule::Base},     // 060
    {.name = "PLAYED", .arguments = 1, .results = 1, .baseNumber = 64, .rule = Rule::Base},                        // 061
    {.name = "RANDOM_ULONG", .arguments = 2, .results = 1, .baseNumber = 65, .rule = Rule::Base},                  // 062
    {.name = "SET_GAMESPEED", .arguments = 1, .results = 0, .baseNumber = 66, .rule = Rule::Base},                 // 063
    {.name = "CALL_IN_NEAR", .arguments = 8, .results = 1, .baseNumber = 67, .rule = Rule::Base},                  // 064
    {.name = "OVERRIDE_STATE_ANIMATION", .arguments = 2, .results = 0, .baseNumber = 68, .rule = Rule::Base},      // 065
    {.name = "CREATURE_CREATE_RELATIVE_TO_CREATURE",
     .arguments = 7,
     .results = 1,
     .baseNumber = 69,
     .rule = Rule::ExtraOnTop},                                                                                      // 066
    {.name = "CREATURE_LEARN_EVERYTHING", .arguments = 1, .results = 0, .baseNumber = 70, .rule = Rule::Base},       // 067
    {.name = "CREATURE_SET_KNOWS_ACTION", .arguments = 5, .results = 0, .baseNumber = 71, .rule = Rule::ExtraOnTop}, // 068
    {.name = "CREATURE_SET_AGENDA_PRIORITY", .arguments = 2, .results = 0, .baseNumber = 72, .rule = Rule::Base},    // 069
    {.name = "CREATURE_TURN_OFF_ALL_DESIRES", .arguments = 1, .results = 0, .baseNumber = 73, .rule = Rule::Base},   // 070
    {.name = "CREATURE_LEARN_DISTINCTION_ABOUT_ACTIVITY_OBJECT",
     .arguments = 4,
     .results = 0,
     .baseNumber = 74,
     .rule = Rule::Base},                                                                                      // 071
    {.name = "CREATURE_DO_ACTION", .arguments = 4, .results = 0, .baseNumber = 75, .rule = Rule::Base},        // 072
    {.name = "IN_CREATURE_HAND", .arguments = 2, .results = 1, .baseNumber = 76, .rule = Rule::Base},          // 073
    {.name = "CREATURE_SET_DESIRE_VALUE", .arguments = 3, .results = 0, .baseNumber = 77, .rule = Rule::Base}, // 074
    {.name = "CREATURE_SET_DESIRE_ACTIVATED",
     .arguments = 3,
     .results = 0,
     .baseNumber = 79,
     .rule = Rule::NotResearched},                                                                                 // 075
    {.name = "CREATURE_SET_DESIRE_ACTIVATED", .arguments = 2, .results = 0, .baseNumber = 79, .rule = Rule::Base}, // 076
    {.name = "CREATURE_SET_DESIRE_MAXIMUM", .arguments = 3, .results = 0, .baseNumber = 80, .rule = Rule::Base},   // 077
    {.name = "CONVERT_CAMERA_POSITION", .arguments = 1, .results = 3, .baseNumber = 81, .rule = Rule::Base},       // 078
    {.name = "CONVERT_CAMERA_FOCUS", .arguments = 1, .results = 3, .baseNumber = 82, .rule = Rule::Base},          // 079
    {.name = "CREATURE_SET_PLAYER", .arguments = 2, .results = 0, .baseNumber = 83, .rule = Rule::Changed},        // 080
    {.name = "CREATURE_INITIALISE_NUM_TIMES_PERFORMED_ACTION",
     .arguments = 2,
     .results = 0,
     .baseNumber = 85,
     .rule = Rule::Base}, // 081
    {.name = "CREATURE_GET_NUM_TIMES_ACTION_PERFORMED",
     .arguments = 2,
     .results = 1,
     .baseNumber = 86,
     .rule = Rule::Base},                                                                                                 // 082
    {.name = "GET_OBJECT_DROPPED", .arguments = 1, .results = 1, .baseNumber = 88, .rule = Rule::Base},                   // 083
    {.name = "CLEAR_DROPPED_BY_OBJECT", .arguments = 1, .results = 0, .baseNumber = 89, .rule = Rule::Base},              // 084
    {.name = "CREATE_REACTION", .arguments = 2, .results = 0, .baseNumber = 90, .rule = Rule::Base},                      // 085
    {.name = "REMOVE_REACTION", .arguments = 1, .results = 0, .baseNumber = 91, .rule = Rule::Base},                      // 086
    {.name = "GET_COUNTDOWN_TIMER", .arguments = 0, .results = 1, .baseNumber = 92, .rule = Rule::Base},                  // 087
    {.name = "START_DUAL_CAMERA", .arguments = 2, .results = 0, .baseNumber = 93, .rule = Rule::Base},                    // 088
    {.name = "UPDATE_DUAL_CAMERA", .arguments = 2, .results = 0, .baseNumber = 94, .rule = Rule::Base},                   // 089
    {.name = "RELEASE_DUAL_CAMERA", .arguments = 0, .results = 0, .baseNumber = 95, .rule = Rule::Base},                  // 090
    {.name = "SET_CREATURE_HELP", .arguments = 1, .results = 0, .baseNumber = 96, .rule = Rule::Base},                    // 091
    {.name = "GET_TARGET_OBJECT", .arguments = 1, .results = 1, .baseNumber = 97, .rule = Rule::Base},                    // 092
    {.name = "CREATURE_DESIRE_IS", .arguments = 2, .results = 1, .baseNumber = 98, .rule = Rule::Base},                   // 093
    {.name = "COUNTDOWN_TIMER_EXISTS", .arguments = 0, .results = 1, .baseNumber = 99, .rule = Rule::Base},               // 094
    {.name = "LOOK_GAME_THING", .arguments = 2, .results = 0, .baseNumber = 100, .rule = Rule::Base},                     // 095
    {.name = "GET_OBJECT_DESTINATION", .arguments = 1, .results = 3, .baseNumber = 101, .rule = Rule::Base},              // 096
    {.name = "CREATURE_FORCE_FINISH", .arguments = 1, .results = 0, .baseNumber = 102, .rule = Rule::Base},               // 097
    {.name = "GET_ACTION_TEXT_FOR_OBJECT", .arguments = 1, .results = 1, .baseNumber = 104, .rule = Rule::Base},          // 098
    {.name = "CREATE_DUAL_CAMERA_WITH_POINT", .arguments = 4, .results = 0, .baseNumber = 105, .rule = Rule::Base},       // 099
    {.name = "SET_CAMERA_TO_FACE_OBJECT", .arguments = 2, .results = 0, .baseNumber = 106, .rule = Rule::Base},           // 100
    {.name = "MOVE_CAMERA_TO_FACE_OBJECT", .arguments = 3, .results = 0, .baseNumber = 107, .rule = Rule::Base},          // 101
    {.name = "GET_MOON_PERCENTAGE", .arguments = 0, .results = 1, .baseNumber = 108, .rule = Rule::Base},                 // 102
    {.name = "POPULATE_CONTAINER", .arguments = 4, .results = 0, .baseNumber = 109, .rule = Rule::Base},                  // 103
    {.name = "ADD_REFERENCE", .arguments = 1, .results = 1, .baseNumber = 110, .rule = Rule::Base},                       // 104
    {.name = "REMOVE_REFERENCE", .arguments = 1, .results = 1, .baseNumber = 111, .rule = Rule::Base},                    // 105
    {.name = "SET_GAME_TIME", .arguments = 1, .results = 0, .baseNumber = 112, .rule = Rule::Base},                       // 106
    {.name = "GET_GAME_TIME", .arguments = 0, .results = 1, .baseNumber = 113, .rule = Rule::Base},                       // 107
    {.name = "GET_REAL_TIME", .arguments = 0, .results = 1, .baseNumber = 114, .rule = Rule::Base},                       // 108
    {.name = "GET_REAL_DAY", .arguments = 0, .results = 1, .baseNumber = 116, .rule = Rule::Base},                        // 109
    {.name = "GET_REAL_DAY", .arguments = 0, .results = 1, .baseNumber = 116, .rule = Rule::Base},                        // 110
    {.name = "GET_REAL_MONTH", .arguments = 0, .results = 1, .baseNumber = 117, .rule = Rule::Base},                      // 111
    {.name = "GET_REAL_YEAR", .arguments = 0, .results = 1, .baseNumber = 118, .rule = Rule::Base},                       // 112
    {.name = "RUN_CAMERA_PATH", .arguments = 1, .results = 0, .baseNumber = 119, .rule = Rule::Base},                     // 113
    {.name = "START_DIALOGUE", .arguments = 0, .results = 1, .baseNumber = 120, .rule = Rule::Base},                      // 114
    {.name = "END_DIALOGUE", .arguments = 0, .results = 0, .baseNumber = 121, .rule = Rule::Base},                        // 115
    {.name = "IS_SPIRIT_READY", .arguments = 0, .results = 1, .baseNumber = 122, .rule = Rule::Base},                     // 116
    {.name = "CHANGE_WEATHER_PROPERTIES", .arguments = 6, .results = 0, .baseNumber = 123, .rule = Rule::Base},           // 117
    {.name = "CHANGE_LIGHTNING_PROPERTIES", .arguments = 5, .results = 0, .baseNumber = 124, .rule = Rule::Base},         // 118
    {.name = "CHANGE_TIME_FADE_PROPERTIES", .arguments = 3, .results = 0, .baseNumber = 125, .rule = Rule::Base},         // 119
    {.name = "CHANGE_CLOUD_PROPERTIES", .arguments = 4, .results = 0, .baseNumber = 126, .rule = Rule::Base},             // 120
    {.name = "SET_HEADING_AND_SPEED", .arguments = 8, .results = 0, .baseNumber = 127, .rule = Rule::ExtraOnTop},         // 121
    {.name = "START_GAME_SPEED", .arguments = 0, .results = 0, .baseNumber = 128, .rule = Rule::Base},                    // 122
    {.name = "END_GAME_SPEED", .arguments = 0, .results = 0, .baseNumber = 129, .rule = Rule::Base},                      // 123
    {.name = "BUILD_BUILDING", .arguments = 4, .results = 0, .baseNumber = 130, .rule = Rule::Base},                      // 124
    {.name = "SET_AFFECTED_BY_WIND", .arguments = 2, .results = 0, .baseNumber = 131, .rule = Rule::Base},                // 125
    {.name = "WIDESCREEN_TRANSISTION_FINISHED", .arguments = 0, .results = 1, .baseNumber = 132, .rule = Rule::Base},     // 126
    {.name = "GET_RESOURCE", .arguments = 2, .results = 1, .baseNumber = 133, .rule = Rule::Base},                        // 127
    {.name = "ADD_RESOURCE", .arguments = 3, .results = 1, .baseNumber = 134, .rule = Rule::Base},                        // 128
    {.name = "REMOVE_RESOURCE", .arguments = 3, .results = 1, .baseNumber = 135, .rule = Rule::Base},                     // 129
    {.name = "GET_TARGET_RELATIVE_POS", .arguments = 8, .results = 3, .baseNumber = 136, .rule = Rule::Base},             // 130
    {.name = "STOP_POINTING", .arguments = 1, .results = 0, .baseNumber = 137, .rule = Rule::Base},                       // 131
    {.name = "STOP_LOOKING", .arguments = 1, .results = 0, .baseNumber = 138, .rule = Rule::Base},                        // 132
    {.name = "LOOK_AT_POSITION", .arguments = 4, .results = 0, .baseNumber = 139, .rule = Rule::Base},                    // 133
    {.name = "PLAY_SPIRIT_ANIM", .arguments = 5, .results = 0, .baseNumber = 140, .rule = Rule::Base},                    // 134
    {.name = "CALL_IN_NOT_NEAR", .arguments = 8, .results = 1, .baseNumber = 141, .rule = Rule::Base},                    // 135
    {.name = "SET_CAMERA_ZONE", .arguments = 1, .results = 0, .baseNumber = 142, .rule = Rule::Base},                     // 136
    {.name = "GET_OBJECT_STATE", .arguments = 1, .results = 1, .baseNumber = 143, .rule = Rule::Base},                    // 137
    {.name = "SET_TIMER_TIME", .arguments = 2, .results = 0, .baseNumber = 145, .rule = Rule::Base},                      // 138
    {.name = "CREATE_TIMER", .arguments = 1, .results = 1, .baseNumber = 146, .rule = Rule::Base},                        // 139
    {.name = "GET_TIMER_TIME_REMAINING", .arguments = 1, .results = 1, .baseNumber = 147, .rule = Rule::Base},            // 140
    {.name = "GET_TIMER_TIME_SINCE_SET", .arguments = 1, .results = 1, .baseNumber = 148, .rule = Rule::Base},            // 141
    {.name = "MOVE_MUSIC", .arguments = 2, .results = 0, .baseNumber = 149, .rule = Rule::Base},                          // 142
    {.name = "GET_INCLUSION_DISTANCE", .arguments = 0, .results = 1, .baseNumber = 150, .rule = Rule::Base},              // 143
    {.name = "GET_LAND_HEIGHT", .arguments = 3, .results = 1, .baseNumber = 151, .rule = Rule::Base},                     // 144
    {.name = "LOAD_MAP", .arguments = 1, .results = 0, .baseNumber = 152, .rule = Rule::Base},                            // 145
    {.name = "STOP_ALL_SCRIPTS_EXCLUDING", .arguments = 1, .results = 0, .baseNumber = 153, .rule = Rule::Base},          // 146
    {.name = "STOP_ALL_SCRIPTS_IN_FILES_EXCLUDING", .arguments = 1, .results = 0, .baseNumber = 154, .rule = Rule::Base}, // 147
    {.name = "STOP_SCRIPT", .arguments = 1, .results = 0, .baseNumber = 155, .rule = Rule::Base},                         // 148
    {.name = "CLEAR_CLICKED_OBJECT", .arguments = 0, .results = 0, .baseNumber = 156, .rule = Rule::Base},                // 149
    {.name = "CLEAR_CLICKED_POSITION", .arguments = 0, .results = 0, .baseNumber = 157, .rule = Rule::Base},              // 150
    {.name = "POSITION_CLICKED", .arguments = 4, .results = 1, .baseNumber = 158, .rule = Rule::Base},                    // 151
    {.name = "RELEASE_FROM_SCRIPT", .arguments = 1, .results = 0, .baseNumber = 159, .rule = Rule::Base},                 // 152
    {.name = "GET_OBJECT_HAND_IS_OVER", .arguments = 0, .results = 1, .baseNumber = 160, .rule = Rule::Base},             // 153
    {.name = "ID_POISONED_SIZE", .arguments = 1, .results = 1, .baseNumber = 161, .rule = Rule::Base},                    // 154
    {.name = "IS_POISONED", .arguments = 1, .results = 1, .baseNumber = 162, .rule = Rule::Base},                         // 155
    {.name = "CALL_POISONED_IN", .arguments = 4, .results = 1, .baseNumber = 163, .rule = Rule::Base},                    // 156
    {.name = "CALL_NOT_POISONED_IN", .arguments = 4, .results = 1, .baseNumber = 164, .rule = Rule::Base},                // 157
    {.name = "SPIRIT_PLAYED", .arguments = 1, .results = 1, .baseNumber = 165, .rule = Rule::Base},                       // 158
    {.name = "CLING_SPIRIT", .arguments = 3, .results = 0, .baseNumber = 166, .rule = Rule::Base},                        // 159
    {.name = "FLY_SPIRIT", .arguments = 3, .results = 0, .baseNumber = 167, .rule = Rule::Base},                          // 160
    {.name = "SET_ID_MOVEABLE", .arguments = 2, .results = 0, .baseNumber = 168, .rule = Rule::Base},                     // 161
    {.name = "SET_ID_PICKUPABLE", .arguments = 2, .results = 0, .baseNumber = 169, .rule = Rule::Base},                   // 162
    {.name = "IS_ON_FIRE", .arguments = 1, .results = 1, .baseNumber = 170, .rule = Rule::Base},                          // 163
    {.name = "IS_FIRE_NEAR", .arguments = 4, .results = 1, .baseNumber = 171, .rule = Rule::Base},                        // 164
    {.name = "STOP_SCRIPTS_IN_FILES", .arguments = 1, .results = 0, .baseNumber = 172, .rule = Rule::Base},               // 165
    {.name = "SET_POISONED", .arguments = 2, .results = 0, .baseNumber = 173, .rule = Rule::Base},                        // 166
    {.name = "SET_TEMPERATURE", .arguments = 2, .results = 0, .baseNumber = 174, .rule = Rule::Base},                     // 167
    {.name = "SET_ON_FIRE", .arguments = 3, .results = 0, .baseNumber = 175, .rule = Rule::Base},                         // 168
    {.name = "SET_TARGET", .arguments = 5, .results = 0, .baseNumber = 176, .rule = Rule::Base},                          // 169
    {.name = "WALK_PATH", .arguments = 5, .results = 0, .baseNumber = 177, .rule = Rule::Base},                           // 170
    {.name = "FOCUS_AND_POSITION_FOLLOW", .arguments = 2, .results = 0, .baseNumber = 178, .rule = Rule::Base},           // 171
    {.name = "GET_WALK_PATH_PERCENTAGE", .arguments = 1, .results = 1, .baseNumber = 179, .rule = Rule::Base},            // 172
    {.name = "CAMERA_PROPERTIES", .arguments = 4, .results = 0, .baseNumber = 180, .rule = Rule::Base},                   // 173
    {.name = "ENABLE_DISABLE_MUSIC", .arguments = 2, .results = 0, .baseNumber = 181, .rule = Rule::Base},                // 174
    {.name = "GET_MUSIC_OBJ_DISTANCE", .arguments = 1, .results = 1, .baseNumber = 182, .rule = Rule::Base},              // 175
    {.name = "GET_MUSIC_ENUM_DISTANCE", .arguments = 1, .results = 1, .baseNumber = 183, .rule = Rule::Base},             // 176
    {.name = "SET_MUSIC_PLAY_POSITION", .arguments = 4, .results = 0, .baseNumber = 184, .rule = Rule::Base},             // 177
    {.name = "ATTACH_OBJECT_LEASH_TO_OBJECT", .arguments = 2, .results = 0, .baseNumber = 185, .rule = Rule::Base},       // 178
    {.name = "ATTACH_OBJECT_LEASH_TO_HAND", .arguments = 1, .results = 0, .baseNumber = 186, .rule = Rule::Base},         // 179
    {.name = "DETACH_OBJECT_LEASH", .arguments = 1, .results = 0, .baseNumber = 187, .rule = Rule::Base},                 // 180
    {.name = "SET_CREATURE_ONLY_DESIRE", .arguments = 3, .results = 0, .baseNumber = 188, .rule = Rule::Base},            // 181
    {.name = "SET_CREATURE_ONLY_DESIRE_OFF", .arguments = 1, .results = 0, .baseNumber = 189, .rule = Rule::Base},        // 182
    {.name = "RESTART_MUSIC", .arguments = 2, .results = 0, .baseNumber = 190, .rule = Rule::BaseWithTableCount},         // 183
    {.name = "MUSIC_PLAYED", .arguments = 1, .results = 1, .baseNumber = 350, .rule = Rule::Base},                        // 184
    {.name = "IS_OF_TYPE", .arguments = 3, .results = 1, .baseNumber = 192, .rule = Rule::Base},                          // 185
    {.name = "CLEAR_HIT_OBJECT", .arguments = 0, .results = 0, .baseNumber = 193, .rule = Rule::Base},                    // 186
    {.name = "GAME_THING_HIT", .arguments = 1, .results = 1, .baseNumber = 194, .rule = Rule::Base},                      // 187
    {.name = "SPELL_AT_THING", .arguments = 9, .results = 1, .baseNumber = 195, .rule = Rule::NotResearched},             // 188
    {.name = "SPELL_AT_POS", .arguments = 11, .results = 1, .baseNumber = 196, .rule = Rule::NotResearched},              // 189
    {.name = "CALL_PLAYER_CREATURE", .arguments = 1, .results = 1, .baseNumber = 197, .rule = Rule::Base},                // 190
    {.name = "GET_SLOWEST_SPEED", .arguments = 1, .results = 1, .baseNumber = 198, .rule = Rule::Base},                   // 191
    {.name = "GET_OBJECT_HELD", .arguments = 0, .results = 1, .baseNumber = 199, .rule = Rule::Base},                     // 192
    {.name = "HELP_SYSTEM_ON", .arguments = 0, .results = 1, .baseNumber = 200, .rule = Rule::Base},                      // 193
    {.name = "SHAKE_CAMERA", .arguments = 6, .results = 0, .baseNumber = 201, .rule = Rule::Base},                        // 194
    {.name = "SET_ANIMATION_MODIFY", .arguments = 2, .results = 0, .baseNumber = 202, .rule = Rule::Base},                // 195
    {.name = "SET_AVI_SEQUENCE", .arguments = 2, .results = 0, .baseNumber = 203, .rule = Rule::Base},                    // 196
    {.name = "PLAY GESTURE", .arguments = 5, .results = 0, .baseNumber = 204, .rule = Rule::Base},                        // 197
    {.name = "DEV_FUNCTION", .arguments = 1, .results = 0, .baseNumber = 205, .rule = Rule::Base},                        // 198
    {.name = "HAS_MOUSE_WHEEL", .arguments = 0, .results = 1, .baseNumber = 206, .rule = Rule::Base},                     // 199
    {.name = "NUM_MOUSE_BUTTONS", .arguments = 0, .results = 1, .baseNumber = 207, .rule = Rule::Base},                   // 200
    {.name = "SET_CREATURE_DEV_STAGE", .arguments = 2, .results = 0, .baseNumber = 208, .rule = Rule::Base},              // 201
    {.name = "SET_FIXED_CAM_ROTATION", .arguments = 4, .results = 0, .baseNumber = 209, .rule = Rule::Base},              // 202
    {.name = "SWAP_CREATURE", .arguments = 2, .results = 0, .baseNumber = 210, .rule = Rule::Base},                       // 203
    {.name = "GET_ARENA", .arguments = 5, .results = 1, .baseNumber = 211, .rule = Rule::Base},                           // 204
    {.name = "GET_FOOTBALL_PITCH", .arguments = 1, .results = 1, .baseNumber = 212, .rule = Rule::Base},                  // 205
    {.name = "STOP_ALL_GAMES", .arguments = 1, .results = 0, .baseNumber = 213, .rule = Rule::Base},                      // 206
    {.name = "ATTACH_TO_GAME", .arguments = 3, .results = 0, .baseNumber = 214, .rule = Rule::Base},                      // 207
    {.name = "DETACH_FROM_GAME", .arguments = 3, .results = 0, .baseNumber = 215, .rule = Rule::Base},                    // 208
    {.name = "DETACH_UNDEFINED_FROM_GAME", .arguments = 2, .results = 0, .baseNumber = 216, .rule = Rule::Base},          // 209
    {.name = "SET_ONLY_FOR_SCRIPTS", .arguments = 2, .results = 0, .baseNumber = 217, .rule = Rule::Base},                // 210
    {.name = "START_MATCH_WITH_REFEREE", .arguments = 2, .results = 0, .baseNumber = 218, .rule = Rule::Base},            // 211
    {.name = "GAME_TEAM_SIZE", .arguments = 2, .results = 0, .baseNumber = 219, .rule = Rule::Base},                      // 212
    {.name = "GAME_TYPE", .arguments = 1, .results = 1, .baseNumber = 220, .rule = Rule::Base},                           // 213
    {.name = "GAME_SUB_TYPE", .arguments = 1, .results = 1, .baseNumber = 221, .rule = Rule::Base},                       // 214
    {.name = "IS_LEASHED", .arguments = 1, .results = 1, .baseNumber = 222, .rule = Rule::Base},                          // 215
    {.name = "SET_CREATURE_HOME", .arguments = 4, .results = 0, .baseNumber = 223, .rule = Rule::Base},                   // 216
    {.name = "GET_HIT_OBJECT", .arguments = 0, .results = 1, .baseNumber = 224, .rule = Rule::Base},                      // 217
    {.name = "GET_OBJECT_WHICH_HIT", .arguments = 0, .results = 1, .baseNumber = 225, .rule = Rule::Base},                // 218
    {.name = "GET_NEAREST_TOWN_OF_PLAYER", .arguments = 5, .results = 1, .baseNumber = 226, .rule = Rule::Base},          // 219
    {.name = "SPELL_AT_POINT", .arguments = 5, .results = 1, .baseNumber = 227, .rule = Rule::Base},                      // 220
    {.name = "SET_ATTACK_OWN_TOWN", .arguments = 2, .results = 0, .baseNumber = 228, .rule = Rule::Base},                 // 221
    {.name = "IS_FIGHTING", .arguments = 1, .results = 1, .baseNumber = 229, .rule = Rule::Base},                         // 222
    {.name = "SET_MAGIC_RADIUS", .arguments = 2, .results = 0, .baseNumber = 230, .rule = Rule::Base},                    // 223
    {.name = "TEMP_TEXT_WITH_NUMBER", .arguments = 5, .results = 0, .baseNumber = 231, .rule = Rule::ExtraOnTop},         // 224
    {.name = "RUN_TEXT_WITH_NUMBER", .arguments = 5, .results = 0, .baseNumber = 232, .rule = Rule::ExtraOnTop},          // 225
    {.name = "CREATURE_SPELL_REVERSION", .arguments = 2, .results = 0, .baseNumber = 233, .rule = Rule::Base},            // 226
    {.name = "GET_DESIRE", .arguments = 2, .results = 1, .baseNumber = 234, .rule = Rule::Base},                          // 227
    {.name = "GET_EVENTS_PER_SECOND", .arguments = 1, .results = 1, .baseNumber = 235, .rule = Rule::Base},               // 228
    {.name = "GET_TIME_SINCE", .arguments = 1, .results = 1, .baseNumber = 236, .rule = Rule::Base},                      // 229
    {.name = "GET_TOTAL_EVENTS", .arguments = 1, .results = 1, .baseNumber = 237, .rule = Rule::Base},                    // 230
    {.name = "UPDATE SNAPSHOT", .arguments = -1, .results = 0, .baseNumber = 238, .rule = Rule::Base},                    // 231
    {.name = "CREATE_REWARD", .arguments = 5, .results = 1, .baseNumber = 239, .rule = Rule::Base},                       // 232
    {.name = "CREATE_REWARD_IN_TOWN", .arguments = 6, .results = 1, .baseNumber = 240, .rule = Rule::Base},               // 233
    {.name = "SET_FADE", .arguments = 4, .results = 0, .baseNumber = 241, .rule = Rule::Base},                            // 234
    {.name = "SET_FADE_IN", .arguments = 1, .results = 0, .baseNumber = 242, .rule = Rule::Base},                         // 235
    {.name = "FADE_FINISHED", .arguments = 0, .results = 1, .baseNumber = 243, .rule = Rule::Base},                       // 236
    {.name = "SET_PLAYER_MAGIC", .arguments = 3, .results = 0, .baseNumber = 244, .rule = Rule::Base},                    // 237
    {.name = "HAS_PLAYER_MAGIC", .arguments = 2, .results = 1, .baseNumber = 245, .rule = Rule::Base},                    // 238
    {.name = "SPIRIT_SPEAKS", .arguments = 2, .results = 1, .baseNumber = 246, .rule = Rule::Base},                       // 239
    {.name = "BELIEF_FOR_PLAYER", .arguments = 2, .results = 1, .baseNumber = 247, .rule = Rule::Base},                   // 240
    {.name = "GET_HELP", .arguments = 1, .results = 1, .baseNumber = 248, .rule = Rule::Base},                            // 241
    {.name = "SET_LEASH_WORKS", .arguments = 2, .results = 0, .baseNumber = 249, .rule = Rule::Base},                     // 242
    {.name = "LOAD_MY_CREATURE", .arguments = 3, .results = 0, .baseNumber = 250, .rule = Rule::Base},                    // 243
    {.name = "OBJECT_RELATIVE_BELIEF", .arguments = 3, .results = 0, .baseNumber = 251, .rule = Rule::Base},              // 244
    {.name = "CREATE_WITH_ANGLE_AND_SCALE", .arguments = 7, .results = 1, .baseNumber = 252, .rule = Rule::Base},         // 245
    {.name = "SET_HELP_SYSTEM", .arguments = 1, .results = 0, .baseNumber = 253, .rule = Rule::Base},                     // 246
    {.name = "SET_VIRTUAL_INFLUENCE", .arguments = 2, .results = 0, .baseNumber = 254, .rule = Rule::Base},               // 247
    {.name = "SET_ACTIVE", .arguments = 2, .results = 0, .baseNumber = 255, .rule = Rule::Base},                          // 248
    {.name = "THING_VALID", .arguments = 1, .results = 1, .baseNumber = 256, .rule = Rule::Base},                         // 249
    {.name = "VORTEX_FADE_OUT", .arguments = 1, .results = 0, .baseNumber = 257, .rule = Rule::Base},                     // 250
    {.name = "REMOVE_REACTION_OF_TYPE", .arguments = 2, .results = 0, .baseNumber = 258, .rule = Rule::Base},             // 251
    {.name = "CREATURE_LEARN_EVERYTHING_EXCLUDING", .arguments = 2, .results = 0, .baseNumber = 259, .rule = Rule::Base}, // 252
    {.name = "PLAYED_PERCENTAGE", .arguments = 1, .results = 1, .baseNumber = 260, .rule = Rule::Base},                   // 253
    {.name = "OBJECT_CAST_BY_OBJECT", .arguments = 2, .results = 1, .baseNumber = 261, .rule = Rule::Base},               // 254
    {.name = "IS_WIND_MAGIC_AT_POS", .arguments = 1, .results = 1, .baseNumber = 262, .rule = Rule::Base},                // 255
    {.name = "CREATE_MIST", .arguments = 9, .results = 1, .baseNumber = 263, .rule = Rule::Base},                         // 256
    {.name = "SET_MIST_FADE", .arguments = 6, .results = 0, .baseNumber = 264, .rule = Rule::Base},                       // 257
    {.name = "GET_OBJECT_FADE", .arguments = 1, .results = 1, .baseNumber = 265, .rule = Rule::Base},                     // 258
    {.name = "PLAY HAND DEMO", .arguments = 3, .results = 0, .baseNumber = 266, .rule = Rule::Base},                      // 259
    {.name = "IS_PLAYING_HAND_DEMO", .arguments = 0, .results = 1, .baseNumber = 267, .rule = Rule::Base},                // 260
    {.name = "GET_ARSE_POSITION", .arguments = 1, .results = 3, .baseNumber = 268, .rule = Rule::Base},                   // 261
    {.name = "IS_LEASHED_TO_OBJECT", .arguments = 2, .results = 1, .baseNumber = 269, .rule = Rule::Base},                // 262
    {.name = "GET_INTERACTION_MAGNITUDE", .arguments = 1, .results = 1, .baseNumber = 270, .rule = Rule::Base},           // 263
    {.name = "IS_CREATURE_AVAILABLE", .arguments = 1, .results = 1, .baseNumber = 271, .rule = Rule::Base},               // 264
    {.name = "CREATE_HIGHLIGHT", .arguments = 5, .results = 1, .baseNumber = 272, .rule = Rule::Base},                    // 265
    {.name = "GET_OBJECT_HELD", .arguments = 1, .results = 1, .baseNumber = 273, .rule = Rule::Base},                     // 266
    {.name = "GET_ACTION_COUNT", .arguments = 2, .results = 1, .baseNumber = 274, .rule = Rule::Base},                    // 267
    {.name = "GET_OBJECT_LEASH_TYPE", .arguments = 1, .results = 1, .baseNumber = 275, .rule = Rule::Base},               // 268
    {.name = "SET_FOCUS_FOLLOW", .arguments = 1, .results = 0, .baseNumber = 276, .rule = Rule::Base},                    // 269
    {.name = "SET_POSITION_FOLLOW", .arguments = 1, .results = 0, .baseNumber = 277, .rule = Rule::Base},                 // 270
    {.name = "SET_FOCUS_AND_POSITION_FOLLOW", .arguments = 2, .results = 0, .baseNumber = 278, .rule = Rule::Base},       // 271
    {.name = "SET_CAMERA_LENS", .arguments = 1, .results = 0, .baseNumber = 279, .rule = Rule::Base},                     // 272
    {.name = "MOVE_CAMERA_LENS", .arguments = 2, .results = 0, .baseNumber = 280, .rule = Rule::Base},                    // 273
    {.name = "CREATURE_REACTION", .arguments = 2, .results = 0, .baseNumber = 281, .rule = Rule::Base},                   // 274
    {.name = "CREATURE_IN_DEV_SCRIPT", .arguments = 2, .results = 0, .baseNumber = 282, .rule = Rule::Base},              // 275
    {.name = "STORE_CAMERA_DETAILS", .arguments = 0, .results = 0, .baseNumber = 283, .rule = Rule::Base},                // 276
    {.name = "RESTORE_CAMERA_DETAILS", .arguments = 0, .results = 0, .baseNumber = 284, .rule = Rule::Base},              // 277
    {.name = "START_ANGLE_SOUND", .arguments = 1, .results = 0, .baseNumber = 348, .rule = Rule::Base},                   // 278
    {.name = "SET_CAMERA_POS_FOC_LENS", .arguments = 7, .results = 0, .baseNumber = 286, .rule = Rule::Base},             // 279
    {.name = "MOVE_CAMERA_POS_FOC_LENS", .arguments = 8, .results = 0, .baseNumber = 287, .rule = Rule::Base},            // 280
    {.name = "GAME_TIME_ON_OFF", .arguments = 1, .results = 0, .baseNumber = 288, .rule = Rule::Base},                    // 281
    {.name = "MOVE_GAME_TIME", .arguments = 2, .results = 0, .baseNumber = 289, .rule = Rule::Base},                      // 282
    {.name = "SET_HIGH_GRAPHICS_DETAIL", .arguments = 2, .results = 0, .baseNumber = 290, .rule = Rule::Base},            // 283
    {.name = "SET_SKELETON", .arguments = 2, .results = 0, .baseNumber = 291, .rule = Rule::Base},                        // 284
    {.name = "IS_SKELETON", .arguments = 1, .results = 1, .baseNumber = 292, .rule = Rule::Base},                         // 285
    {.name = "PLAYER_SPELL_CAST_TIME", .arguments = 1, .results = 1, .baseNumber = 293, .rule = Rule::Base},              // 286
    {.name = "PLAYER_SPELL_LAST_CAST", .arguments = 1, .results = 1, .baseNumber = 294, .rule = Rule::Base},              // 287
    {.name = "GET_LAST_SPELL_CAST_POS", .arguments = 1, .results = 3, .baseNumber = 295, .rule = Rule::Base},             // 288
    {.name = "ADD_SPOT_VISUAL_TARGET_POS", .arguments = 4, .results = 0, .baseNumber = 296, .rule = Rule::Base},          // 289
    {.name = "ADD_SPOT_VISUAL_TARGET_OBJECT", .arguments = 2, .results = 0, .baseNumber = 297, .rule = Rule::Base},       // 290
    {.name = "SET_INDESTRUCTABLE", .arguments = 2, .results = 0, .baseNumber = 298, .rule = Rule::Base},                  // 291
    {.name = "SET_GRAPHICS_CLIPPING", .arguments = 2, .results = 0, .baseNumber = 299, .rule = Rule::Base},               // 292
    {.name = "SPIRIT_APPEAR", .arguments = 1, .results = 0, .baseNumber = 300, .rule = Rule::Base},                       // 293
    {.name = "SPIRIT_DISAPPEAR", .arguments = 1, .results = 0, .baseNumber = 301, .rule = Rule::Base},                    // 294
    {.name = "SET_FOCUS_ON_OBJECT", .arguments = 2, .results = 0, .baseNumber = 302, .rule = Rule::Base},                 // 295
    {.name = "RELEASE_OBJECT_FOCUS", .arguments = 1, .results = 0, .baseNumber = 303, .rule = Rule::Base},                // 296
    {.name = "IMMERSION_EXISTS", .arguments = 0, .results = 1, .baseNumber = 304, .rule = Rule::Base},                    // 297
    {.name = "SET_DRAW_LEASH", .arguments = 1, .results = 0, .baseNumber = 305, .rule = Rule::Base},                      // 298
    {.name = "SET_DRAW_HIGHLIGHT", .arguments = 1, .results = 0, .baseNumber = 306, .rule = Rule::Base},                  // 299
    {.name = "SET_OPEN_CLOSE", .arguments = 2, .results = 0, .baseNumber = 307, .rule = Rule::Base},                      // 300
    {.name = "SET_INTRO_BUILDING", .arguments = 1, .results = 0, .baseNumber = 308, .rule = Rule::Base},                  // 301
    {.name = "CREATURE_FORCE_FRIENDS", .arguments = 3, .results = 0, .baseNumber = 309, .rule = Rule::Base},              // 302
    {.name = "MOVE_COMPUTER_PLAYER_POSITION", .arguments = 6, .results = 0, .baseNumber = 310, .rule = Rule::Base},       // 303
    {.name = "ENABLE_DISABLE_COMPUTER_PLAYER", .arguments = 2, .results = 0, .baseNumber = 345, .rule = Rule::Base},      // 304
    {.name = "GET_COMPUTER_PLAYER_POSITION", .arguments = 1, .results = 3, .baseNumber = 312, .rule = Rule::Base},        // 305
    {.name = "SET_COMPUTER_PLAYER_POSITION", .arguments = 5, .results = 0, .baseNumber = 313, .rule = Rule::Base},        // 306
    {.name = "GET_STORED_CAMERA_POSITION", .arguments = 0, .results = 3, .baseNumber = 314, .rule = Rule::Base},          // 307
    {.name = "GET_STORED_CAMERA_FOCUS", .arguments = 0, .results = 3, .baseNumber = 315, .rule = Rule::Base},             // 308
    {.name = "CALL_NEAR_IN_STATE", .arguments = 8, .results = 1, .baseNumber = 316, .rule = Rule::Base},                  // 309
    {.name = "SET_CREATURE_SOUND", .arguments = 1, .results = 0, .baseNumber = 317, .rule = Rule::Base},                  // 310
    {.name = "CREATURE_INTERACTING_WITH", .arguments = 2, .results = 1, .baseNumber = 318, .rule = Rule::Base},           // 311
    {.name = "SET_SUN_DRAW", .arguments = 1, .results = 0, .baseNumber = 319, .rule = Rule::Base},                        // 312
    {.name = "OBJECT_INFO_BITS", .arguments = 1, .results = 1, .baseNumber = 320, .rule = Rule::Base},                    // 313
    {.name = "SET_HURT_BY_FIRE", .arguments = 2, .results = 0, .baseNumber = 321, .rule = Rule::Base},                    // 314
    {.name = "CONFINED_OBJECT", .arguments = 5, .results = 0, .baseNumber = 322, .rule = Rule::Base},                     // 315
    {.name = "CLEAR_CONFINED_OBJECT", .arguments = 1, .results = 0, .baseNumber = 323, .rule = Rule::Base},               // 316
    {.name = "GET_OBJECT_FLOCK", .arguments = 1, .results = 1, .baseNumber = 324, .rule = Rule::Base},                    // 317
    {.name = "SET_PLAYER_BELIEF", .arguments = 3, .results = 0, .baseNumber = 325, .rule = Rule::Base},                   // 318
    {.name = "PLAY_JC_SPECIAL", .arguments = 1, .results = 0, .baseNumber = 326, .rule = Rule::Base},                     // 319
    {.name = "IS_PLAYING_JC_SPECIAL", .arguments = 1, .results = 1, .baseNumber = 327, .rule = Rule::Base},               // 320
    {.name = "VORTEX_PARAMETERS", .arguments = 8, .results = 0, .baseNumber = 328, .rule = Rule::Base},                   // 321
    {.name = "LOAD_CREATURE", .arguments = 6, .results = 0, .baseNumber = 329, .rule = Rule::Base},                       // 322
    {.name = "IS_SPELL_CHARGING", .arguments = 1, .results = 1, .baseNumber = 330, .rule = Rule::Base},                   // 323
    {.name = "IS_THAT_SPELL_CHARGING", .arguments = 2, .results = 1, .baseNumber = 331, .rule = Rule::Base},              // 324
    {.name = "OPPOSING_CREATURE", .arguments = 1, .results = 1, .baseNumber = 332, .rule = Rule::Base},                   // 325
    {.name = "FLOCK_WITHIN_LIMITS", .arguments = 1, .results = 1, .baseNumber = 333, .rule = Rule::Base},                 // 326
    {.name = "HIGHLIGHT_PROPERTIES", .arguments = 3, .results = 0, .baseNumber = 334, .rule = Rule::Base},                // 327
    {.name = "LAST_MUSIC_LINE", .arguments = 1, .results = 1, .baseNumber = 335, .rule = Rule::Base},                     // 328
    {.name = "HAND_DEMO_TRIGGER", .arguments = 0, .results = 1, .baseNumber = 336, .rule = Rule::Base},                   // 329
    {.name = "GET_BELLY_POSITION", .arguments = 1, .results = 3, .baseNumber = 337, .rule = Rule::Base},                  // 330
    {.name = "SET_CREATURE_CREED_PROPERTIES", .arguments = 5, .results = 0, .baseNumber = 338, .rule = Rule::Base},       // 331
    {.name = "GAME_THING_CAN_VIEW_CAMERA", .arguments = 2, .results = 1, .baseNumber = 339, .rule = Rule::Base},          // 332
    {.name = "GAME_PLAY_SAY_SOUND_EFFECT", .arguments = 6, .results = 0, .baseNumber = 340, .rule = Rule::Base},          // 333
    {.name = "SET_TOWN_DESIRE_BOOST", .arguments = 3, .results = 0, .baseNumber = 341, .rule = Rule::Base},               // 334
    {.name = "IS_LOCKED_INTERACTION", .arguments = 1, .results = 1, .baseNumber = 342, .rule = Rule::Base},               // 335
    {.name = "SET_CREATURE_NAME", .arguments = 2, .results = 0, .baseNumber = 343, .rule = Rule::Base},                   // 336
    {.name = "COMPUTER_PLAYER_READY", .arguments = 1, .results = 1, .baseNumber = 344, .rule = Rule::Base},               // 337
    {.name = "ENABLE_DISABLE_COMPUTER_PLAYER", .arguments = 2, .results = 0, .baseNumber = 345, .rule = Rule::Base},      // 338
    {.name = "CLEAR_ACTOR_MIND", .arguments = 1, .results = 0, .baseNumber = 346, .rule = Rule::Base},                    // 339
    {.name = "ENTER_EXIT_CITADEL", .arguments = 1, .results = 0, .baseNumber = 347, .rule = Rule::Base},                  // 340
    {.name = "START_ANGLE_SOUND", .arguments = 1, .results = 0, .baseNumber = 348, .rule = Rule::Base},                   // 341
    {.name = "THING_JC_SPECIAL", .arguments = 4, .results = 0, .baseNumber = 349, .rule = Rule::ExtraOnTop},              // 342
    {.name = "MUSIC_PLAYED", .arguments = 1, .results = 1, .baseNumber = 350, .rule = Rule::Base},                        // 343
    {.name = "UPDATE SNAPSHOT_PICTURE", .arguments = 11, .results = 0, .baseNumber = 351, .rule = Rule::Base},            // 344
    {.name = "STOP_SCRIPTS_IN_FILES_EXCLUDING", .arguments = 2, .results = 0, .baseNumber = 352, .rule = Rule::Base},     // 345
    {.name = "CREATE_RANDOM_VILLAGER_OF_TRIBE", .arguments = 4, .results = 1, .baseNumber = 353, .rule = Rule::Base},     // 346
    {.name = "TOGGLE_LEASH", .arguments = 1, .results = 0, .baseNumber = 354, .rule = Rule::Base},                        // 347
    {.name = "GAME_SET_MANA", .arguments = 2, .results = 0, .baseNumber = 355, .rule = Rule::Base},                       // 348
    {.name = "SET_MAGIC_PROPERTIES", .arguments = 3, .results = 0, .baseNumber = 356, .rule = Rule::Base},                // 349
    {.name = "SET_GAME_SOUND", .arguments = 1, .results = 0, .baseNumber = 357, .rule = Rule::Base},                      // 350
    {.name = "SEX_IS_MALE", .arguments = 1, .results = 1, .baseNumber = 358, .rule = Rule::Base},                         // 351
    {.name = "GET_FIRST_HELP", .arguments = 1, .results = 1, .baseNumber = 359, .rule = Rule::Base},                      // 352
    {.name = "GET_LAST_HELP", .arguments = 1, .results = 1, .baseNumber = 360, .rule = Rule::Base},                       // 353
    {.name = "IS_ACTIVE", .arguments = 1, .results = 1, .baseNumber = 361, .rule = Rule::Base},                           // 354
    {.name = "SET_BOOKMARK_POSITION", .arguments = 4, .results = 0, .baseNumber = 362, .rule = Rule::Base},               // 355
    {.name = "SET_SCAFFOLD_PROPERTIES", .arguments = 4, .results = 0, .baseNumber = 363, .rule = Rule::Base},             // 356
    {.name = "SET_COMPUTER_PLAYER_PERSONALITY", .arguments = 3, .results = 0, .baseNumber = 364, .rule = Rule::Base},     // 357
    {.name = "SET_COMPUTER_PLAYER_SUPPRESSION", .arguments = 3, .results = 0, .baseNumber = 365, .rule = Rule::Base},     // 358
    {.name = "FORCE_COMPUTER_PLAYER_ACTION", .arguments = 4, .results = 0, .baseNumber = 366, .rule = Rule::Base},        // 359
    {.name = "QUEUE_COMPUTER_PLAYER_ACTION", .arguments = 4, .results = 0, .baseNumber = 367, .rule = Rule::Base},        // 360
    {.name = "GET_TOWN_WITH_ID", .arguments = 1, .results = 1, .baseNumber = 368, .rule = Rule::Base},                    // 361
    {.name = "SET_DISCIPLE", .arguments = 3, .results = 0, .baseNumber = 369, .rule = Rule::Base},                        // 362
    {.name = "RELEASE_COMPUTER_PLAYER", .arguments = 1, .results = 0, .baseNumber = 370, .rule = Rule::Base},             // 363
    {.name = "SET_COMPUTER_PLAYER_SPEED", .arguments = 2, .results = 0, .baseNumber = 371, .rule = Rule::Base},           // 364
    {.name = "SET_FOCUS_FOLLOW_COMPUTER_PLAYER", .arguments = 1, .results = 0, .baseNumber = 372, .rule = Rule::Base},    // 365
    {.name = "SET_POSITION_FOLLOW_COMPUTER_PLAYER", .arguments = 1, .results = 0, .baseNumber = 373, .rule = Rule::Base}, // 366
    {.name = "CALL_COMPUTER_PLAYER", .arguments = 1, .results = 1, .baseNumber = 374, .rule = Rule::Base},                // 367
    {.name = "CALL_BUILDING_IN_TOWN", .arguments = 4, .results = 1, .baseNumber = 375, .rule = Rule::Base},               // 368
    {.name = "SET_CAN_BUILD_WORSHIPSITE", .arguments = 2, .results = 0, .baseNumber = 376, .rule = Rule::Base},           // 369
    {.name = "GET_FACING_CAMERA_POSITION", .arguments = 1, .results = 3, .baseNumber = 377, .rule = Rule::Base},          // 370
    {.name = "SET_COMPUTER_PLAYER_ATTITUDE", .arguments = 3, .results = 0, .baseNumber = 378, .rule = Rule::Base},        // 371
    {.name = "GET_COMPUTER_PLAYER_ATTITUDE", .arguments = 2, .results = 1, .baseNumber = 379, .rule = Rule::Base},        // 372
    {.name = "LOAD_COMPUTER_PLAYER_PERSONALITY", .arguments = 2, .results = 0, .baseNumber = 380, .rule = Rule::Base},    // 373
    {.name = "SAVE_COMPUTER_PLAYER_PERSONALITY", .arguments = 2, .results = 0, .baseNumber = 381, .rule = Rule::Base},    // 374
    {.name = "SET_PLAYER_ALLY", .arguments = 3, .results = 0, .baseNumber = 382, .rule = Rule::Base},                     // 375
    {.name = "CALL_FLYING", .arguments = 6, .results = 1, .baseNumber = 383, .rule = Rule::Base},                         // 376
    {.name = "SET_OBJECT_FADE_IN", .arguments = 2, .results = 0, .baseNumber = 384, .rule = Rule::Base},                  // 377
    {.name = "IS_AFFECTED_BY_SPELL", .arguments = 2, .results = 1, .baseNumber = 385, .rule = Rule::Base},                // 378
    {.name = "SET_MAGIC_IN_OBJECT", .arguments = 3, .results = 0, .baseNumber = 386, .rule = Rule::Base},                 // 379
    {.name = "ID_ADULT_SIZE", .arguments = 1, .results = 1, .baseNumber = 387, .rule = Rule::Base},                       // 380
    {.name = "OBJECT_CAPACITY", .arguments = 1, .results = 1, .baseNumber = 388, .rule = Rule::Base},                     // 381
    {.name = "OBJECT_ADULT_CAPACITY", .arguments = 1, .results = 1, .baseNumber = 389, .rule = Rule::Base},               // 382
    {.name = "SET_CREATURE_AUTO_FIGHTING", .arguments = 2, .results = 0, .baseNumber = 390, .rule = Rule::Base},          // 383
    {.name = "IS_AUTO_FIGHTING", .arguments = 1, .results = 1, .baseNumber = 391, .rule = Rule::Base},                    // 384
    {.name = "SET_CREATURE_QUEUE_FIGHT_MOVE",
     .arguments = 3,
     .results = 0,
     .baseNumber = 392,
     .rule = Rule::NotResearched},                                                                                   // 385
    {.name = "SET_CREATURE_QUEUE_FIGHT_SPELL", .arguments = 2, .results = 0, .baseNumber = 393, .rule = Rule::Base}, // 386
    {.name = "SET_CREATURE_QUEUE_FIGHT_STEP", .arguments = 2, .results = 0, .baseNumber = 394, .rule = Rule::Base},  // 387
    {.name = "GET_CREATURE_FIGHT_ACTION", .arguments = 1, .results = 1, .baseNumber = 395, .rule = Rule::Base},      // 388
    {.name = "CREATURE_FIGHT_QUEUE_HITS", .arguments = 1, .results = 1, .baseNumber = 396, .rule = Rule::Base},      // 389
    {.name = "GET_PLAYER_ALLY", .arguments = 2, .results = 1, .baseNumber = 398, .rule = Rule::Base},                // 390
    {.name = "SET_PLAYER_WIND_RESISTANCE", .arguments = 2, .results = 1, .baseNumber = 399, .rule = Rule::Base},     // 391
    {.name = "GET_PLAYER_WIND_RESISTANCE", .arguments = 2, .results = 1, .baseNumber = 400, .rule = Rule::Base},     // 392
    {.name = "PAUSE_UNPAUSE_CLIMATE_SYSTEM", .arguments = 1, .results = 0, .baseNumber = 401, .rule = Rule::Base},   // 393
    {.name = "PAUSE_UNPAUSE_STORM_CREATION_IN_CLIMATE_SYSTEM",
     .arguments = 1,
     .results = 0,
     .baseNumber = 402,
     .rule = Rule::Base},                                                                                                // 394
    {.name = "GET_MANA_FOR_SPELL", .arguments = 1, .results = 1, .baseNumber = 403, .rule = Rule::Base},                 // 395
    {.name = "KILL_STORMS_IN_AREA", .arguments = 4, .results = 0, .baseNumber = 404, .rule = Rule::Base},                // 396
    {.name = "INSIDE_TEMPLE", .arguments = 0, .results = 1, .baseNumber = 405, .rule = Rule::Base},                      // 397
    {.name = "RESTART_OBJECT", .arguments = 1, .results = 0, .baseNumber = 406, .rule = Rule::Base},                     // 398
    {.name = "SET_GAME_TIME_PROPERTIES", .arguments = 3, .results = 0, .baseNumber = 407, .rule = Rule::Base},           // 399
    {.name = "RESET_GAME_TIME_PROPERTIES", .arguments = 0, .results = 0, .baseNumber = 408, .rule = Rule::Base},         // 400
    {.name = "SOUND_EXISTS", .arguments = 0, .results = 1, .baseNumber = 409, .rule = Rule::Base},                       // 401
    {.name = "GET_TOWN_WORSHIP_DEATHS", .arguments = 1, .results = 1, .baseNumber = 410, .rule = Rule::Base},            // 402
    {.name = "GAME_CLEAR_DIALOGUE", .arguments = 0, .results = 0, .baseNumber = 411, .rule = Rule::Base},                // 403
    {.name = "GAME_CLOSE_DIALOGUE", .arguments = 0, .results = 0, .baseNumber = 412, .rule = Rule::Base},                // 404
    {.name = "GET_HAND_STATE", .arguments = 0, .results = 1, .baseNumber = 413, .rule = Rule::Base},                     // 405
    {.name = "SET_INTERFACE_CITADEL", .arguments = 1, .results = 0, .baseNumber = 414, .rule = Rule::Base},              // 406
    {.name = "MAP_SCRIPT_FUNCTION", .arguments = 1, .results = 0, .baseNumber = 415, .rule = Rule::Base},                // 407
    {.name = "WITHIN_ROTATION", .arguments = 0, .results = 1, .baseNumber = 416, .rule = Rule::Base},                    // 408
    {.name = "GET_PLAYER_TOWN_TOTAL", .arguments = 1, .results = 1, .baseNumber = 417, .rule = Rule::Base},              // 409
    {.name = "SPIRIT_SCREEN_POINT", .arguments = 3, .results = 0, .baseNumber = 418, .rule = Rule::Base},                // 410
    {.name = "KEY_DOWN", .arguments = 1, .results = 1, .baseNumber = 419, .rule = Rule::Base},                           // 411
    {.name = "SET_FIGHT_CAMERA_EXIT", .arguments = 1, .results = 0, .baseNumber = -1, .rule = Rule::New},                // 412
    {.name = "GET_OBJECT_CLICKED", .arguments = 0, .results = 1, .baseNumber = 421, .rule = Rule::Base},                 // 413
    {.name = "GET_MANA", .arguments = 1, .results = 1, .baseNumber = 422, .rule = Rule::Base},                           // 414
    {.name = "CLEAR_PLAYER_SPELL_CHARGING", .arguments = 1, .results = 0, .baseNumber = 423, .rule = Rule::Base},        // 415
    {.name = "STOP_SOUND_EFFECT", .arguments = 3, .results = 0, .baseNumber = 424, .rule = Rule::Base},                  // 416
    {.name = "GET_TOTEM_STATUE", .arguments = 1, .results = 1, .baseNumber = 425, .rule = Rule::Base},                   // 417
    {.name = "SET_SET_ON_FIRE", .arguments = 2, .results = 0, .baseNumber = 426, .rule = Rule::Base},                    // 418
    {.name = "SET_LAND_BALANCE", .arguments = 2, .results = 0, .baseNumber = 427, .rule = Rule::Base},                   // 419
    {.name = "SET_OBJECT_BELIEF_SCALE", .arguments = 2, .results = 0, .baseNumber = 428, .rule = Rule::Base},            // 420
    {.name = "START_IMMERSION", .arguments = 1, .results = 0, .baseNumber = 429, .rule = Rule::Base},                    // 421
    {.name = "STOP_IMMERSION", .arguments = 1, .results = 0, .baseNumber = 430, .rule = Rule::Base},                     // 422
    {.name = "STOP_ALL_IMMERSION", .arguments = 0, .results = 0, .baseNumber = 431, .rule = Rule::Base},                 // 423
    {.name = "SET_CREATURE_IN_TEMPLE", .arguments = 1, .results = 0, .baseNumber = 432, .rule = Rule::Base},             // 424
    {.name = "GAME_DRAW_TEXT", .arguments = 7, .results = 0, .baseNumber = 433, .rule = Rule::Base},                     // 425
    {.name = "GAME_DRAW_TEMP_TEXT", .arguments = 7, .results = 0, .baseNumber = 434, .rule = Rule::Base},                // 426
    {.name = "FADE_ALL_DRAW_TEXT", .arguments = 1, .results = 0, .baseNumber = 435, .rule = Rule::Base},                 // 427
    {.name = "SET_DRAW_TEXT_COLOUR", .arguments = 3, .results = 0, .baseNumber = 436, .rule = Rule::Base},               // 428
    {.name = "SET_CLIPPING_WINDOW", .arguments = 5, .results = 0, .baseNumber = 437, .rule = Rule::Base},                // 429
    {.name = "CLEAR_CLIPPING_WINDOW", .arguments = 1, .results = 0, .baseNumber = 438, .rule = Rule::Base},              // 430
    {.name = "SAVE_GAME_IN_SLOT", .arguments = 1, .results = 0, .baseNumber = 439, .rule = Rule::Base},                  // 431
    {.name = "SET_OBJECT_CARRYING", .arguments = 2, .results = 0, .baseNumber = 440, .rule = Rule::Base},                // 432
    {.name = "POS_VALID_FOR_CREATURE", .arguments = 3, .results = 1, .baseNumber = 441, .rule = Rule::Base},             // 433
    {.name = "GET_TIME_SINCE_OBJECT_ATTACKED", .arguments = 2, .results = 1, .baseNumber = 442, .rule = Rule::Base},     // 434
    {.name = "GET_TOWN_AND_VILLAGER_HEALTH_TOTAL", .arguments = 1, .results = 1, .baseNumber = 443, .rule = Rule::Base}, // 435
    {.name = "GAME_ADD_FOR_BUILDING", .arguments = 2, .results = 0, .baseNumber = 444, .rule = Rule::Base},              // 436
    {.name = "ENABLE_DISABLE_ALIGNMENT_MUSIC", .arguments = 1, .results = 0, .baseNumber = 445, .rule = Rule::Base},     // 437
    {.name = "GET_DEAD_LIVING", .arguments = 4, .results = 1, .baseNumber = 446, .rule = Rule::Base},                    // 438
    {.name = "ATTACH_SOUND_TAG", .arguments = 4, .results = 0, .baseNumber = 447, .rule = Rule::Base},                   // 439
    {.name = "DETACH_SOUND_TAG", .arguments = 3, .results = 0, .baseNumber = 448, .rule = Rule::Base},                   // 440
    {.name = "GET_SACRIFICE_TOTAL", .arguments = 1, .results = 1, .baseNumber = 449, .rule = Rule::Base},                // 441
    {.name = "GAME_SOUND_PLAYING", .arguments = 2, .results = 1, .baseNumber = 450, .rule = Rule::Base},                 // 442
    {.name = "GET_TEMPLE_POSITION", .arguments = 1, .results = 3, .baseNumber = 451, .rule = Rule::Base},                // 443
    {.name = "CREATURE_AUTOSCALE", .arguments = 3, .results = 0, .baseNumber = 452, .rule = Rule::Base},                 // 444
    {.name = "GET_SPELL_ICON_IN_TEMPLE", .arguments = 2, .results = 1, .baseNumber = 453, .rule = Rule::Base},           // 445
    {.name = "GAME_CLEAR_COMPUTER_PLAYER_ACTIONS", .arguments = 1, .results = 0, .baseNumber = 454, .rule = Rule::Base}, // 446
    {.name = "GET_FIRST_IN_CONTAINER", .arguments = 1, .results = 1, .baseNumber = 455, .rule = Rule::Base},             // 447
    {.name = "GET_NEXT_IN_CONTAINER", .arguments = 2, .results = 1, .baseNumber = 456, .rule = Rule::Base},              // 448
    {.name = "GET_TEMPLE_ENTRANCE_POSITION", .arguments = 3, .results = 3, .baseNumber = 457, .rule = Rule::Base},       // 449
    {.name = "SAY_SOUND_EFFECT_PLAYING", .arguments = 2, .results = 1, .baseNumber = 458, .rule = Rule::Base},           // 450
    {.name = "SET_HAND_DEMO_KEYS", .arguments = 1, .results = 0, .baseNumber = 459, .rule = Rule::Base},                 // 451
    {.name = "CAN_SKIP_TUTORIAL", .arguments = 0, .results = 1, .baseNumber = 460, .rule = Rule::Base},                  // 452
    {.name = "CAN_SKIP_CREATURE_TRAINING", .arguments = 0, .results = 1, .baseNumber = 461, .rule = Rule::Base},         // 453
    {.name = "IS_KEEPING_OLD_CREATURE", .arguments = 0, .results = 1, .baseNumber = 462, .rule = Rule::Base},            // 454
    {.name = "CURRENT_PROFILE_HAS_CREATURE", .arguments = 0, .results = 1, .baseNumber = 463, .rule = Rule::Base},       // 455
    {.name = "THING_PLAY_ANIM", .arguments = 3, .results = 0, .baseNumber = -1, .rule = Rule::New},                      // 456
    {.name = "SET_SCRIPT_STATE_WITH_PARAMS", .arguments = 8, .results = 0, .baseNumber = -1, .rule = Rule::New},         // 457
    {.name = "START_COUNTDOWN_TIMER", .arguments = 2, .results = 0, .baseNumber = 84, .rule = Rule::NotResearched},      // 458
    {.name = "END_COUNTDOWN_TIMER", .arguments = 0, .results = 0, .baseNumber = -1, .rule = Rule::New},                  // 459
    {.name = "SET_COUNTDOWN_TIMER_DRAW", .arguments = 1, .results = 0, .baseNumber = -1, .rule = Rule::New},             // 460
    {.name = "SET_OBJECT_SCORE", .arguments = 2, .results = 0, .baseNumber = -1, .rule = Rule::New},                     // 461
    {.name = "GET_OBJECT_SCORE", .arguments = 1, .results = 1, .baseNumber = -1, .rule = Rule::New},                     // 462
    {.name = "SET_CREATURE_FOLLOW_MASTER", .arguments = 2, .results = 0, .baseNumber = -1, .rule = Rule::New},           // 463
    {.name = "SET_CREATURE_DISTANCE_FROM_HOME", .arguments = 2, .results = 0, .baseNumber = -1, .rule = Rule::New},      // 464
    {.name = "GAME_DELETE_FIRE", .arguments = 4, .results = 0, .baseNumber = -1, .rule = Rule::New},                     // 465
    {.name = "GET_OBJECT_EP", .arguments = 2, .results = 3, .baseNumber = -1, .rule = Rule::New},                        // 466
    {.name = "GET_COUNTDOWN_TIMER_TIME", .arguments = 0, .results = 1, .baseNumber = -1, .rule = Rule::New},             // 467
    {.name = "SET_OBJECT_IN_PLAYER_HAND", .arguments = 2, .results = 0, .baseNumber = -1, .rule = Rule::New},            // 468
    {.name = "CREATE_PLAYER_TEMPLE", .arguments = 4, .results = 1, .baseNumber = -1, .rule = Rule::New},                 // 469
    {.name = "START_CANNON_CAMERA", .arguments = 0, .results = 0, .baseNumber = -1, .rule = Rule::New},                  // 470
    {.name = "END_CANNON_CAMERA", .arguments = 0, .results = 0, .baseNumber = -1, .rule = Rule::New},                    // 471
    {.name = "GET_LANDING_POS", .arguments = 5, .results = 3, .baseNumber = -1, .rule = Rule::New},                      // 472
    {.name = "SET_CREATURE_MASTER", .arguments = 2, .results = 0, .baseNumber = -1, .rule = Rule::New},                  // 473
    {.name = "SET_CANNON_PERCENTAGE", .arguments = 1, .results = 0, .baseNumber = -1, .rule = Rule::New},                // 474
    {.name = "SET_DIE_ROLL_CHECK", .arguments = 2, .results = 0, .baseNumber = -1, .rule = Rule::New},                   // 475
    {.name = "SET_CAMERA_HEADING_FOLLOW", .arguments = 2, .results = 0, .baseNumber = -1, .rule = Rule::New},            // 476
    {.name = "SET_CANNON_STRENGTH", .arguments = 1, .results = 0, .baseNumber = -1, .rule = Rule::New},                  // 477
    {.name = "GAME_CREATE_TOWN", .arguments = 5, .results = 1, .baseNumber = -1, .rule = Rule::New},                     // 478
    {.name = "SET_OBJECT_NAVIGATION", .arguments = 2, .results = 0, .baseNumber = -1, .rule = Rule::New},                // 479
    {.name = "DO_ACTION_AT_POS", .arguments = 6, .results = 0, .baseNumber = -1, .rule = Rule::New},                     // 480
    {.name = "GET_OBJECT_DESIRE", .arguments = 3, .results = 1, .baseNumber = -1, .rule = Rule::New},                    // 481
    {.name = "GET_CREATURE_CURRENT_ACTION", .arguments = 1, .results = 1, .baseNumber = -1, .rule = Rule::New},          // 482
    {.name = "GET_CREATURE_SPELL_SKILL", .arguments = 2, .results = 1, .baseNumber = -1, .rule = Rule::New},             // 483
    {.name = "GET_CREATURE_KNOWS_ACTION", .arguments = 2, .results = 1, .baseNumber = -1, .rule = Rule::New},            // 484
    {.name = "CALL_BUILDING_WOODPILE_IN_TOWN", .arguments = 1, .results = 1, .baseNumber = -1, .rule = Rule::New},       // 485
    {.name = "GET_MOUSE_ACROSS", .arguments = 0, .results = 1, .baseNumber = -1, .rule = Rule::New},                     // 486
    {.name = "GET_MOUSE_DOWN", .arguments = 0, .results = 1, .baseNumber = -1, .rule = Rule::New},                       // 487
    {.name = "SET_DOLPHIN_MOVE", .arguments = 7, .results = 0, .baseNumber = -1, .rule = Rule::New},                     // 488
    {.name = "MOUSE_DOWN", .arguments = 1, .results = 1, .baseNumber = -1, .rule = Rule::New},                           // 489
    {.name = "IN_WIDESCREEN", .arguments = 0, .results = 1, .baseNumber = -1, .rule = Rule::New},                        // 490
    {.name = "AFFECTED_BY_SNOW", .arguments = 2, .results = 0, .baseNumber = -1, .rule = Rule::New},                     // 491
    {.name = "SET_DOLPHIN_SPEED", .arguments = 1, .results = 0, .baseNumber = -1, .rule = Rule::New},                    // 492
    {.name = "SET_DOLPHIN_WAIT", .arguments = 1, .results = 0, .baseNumber = -1, .rule = Rule::New},                     // 493
    {.name = "FIRE_GUN", .arguments = 1, .results = 0, .baseNumber = -1, .rule = Rule::New},                             // 494
    {.name = "GUN_ANGLE_PITCH", .arguments = 3, .results = 0, .baseNumber = -1, .rule = Rule::New},                      // 495
    {.name = "SET_OBJECT_TATTOO", .arguments = 3, .results = 0, .baseNumber = -1, .rule = Rule::New},                    // 496
    {.name = "CREATURE_CLEAR_FIGHT_QUEUE", .arguments = 1, .results = 0, .baseNumber = -1, .rule = Rule::New},           // 497
    {.name = "CAN_BE_LEASHED", .arguments = 2, .results = 0, .baseNumber = -1, .rule = Rule::New},                       // 498
    {.name = "SET_BOOKMARK_ON_OBJECT", .arguments = 2, .results = 0, .baseNumber = -1, .rule = Rule::New},               // 499
    {.name = "SET_OBJECT_LIGHTBULB", .arguments = 2, .results = 0, .baseNumber = -1, .rule = Rule::New},                 // 500
    {.name = "SET_CREATURE_CAN_DROP", .arguments = 2, .results = 0, .baseNumber = -1, .rule = Rule::New},                // 501
    {.name = "PLAY_SPIRIT_ANIM_IN_WORLD", .arguments = 6, .results = 0, .baseNumber = -1, .rule = Rule::New},            // 502
    {.name = "SET_OBJECT_COLOUR", .arguments = 4, .results = 0, .baseNumber = -1, .rule = Rule::New},                    // 503
    {.name = "EFFECT_FROM_FILE", .arguments = 1, .results = 1, .baseNumber = -1, .rule = Rule::New},                     // 504
    {.name = "ALEX_SPECIAL_EFFECT_POSITION", .arguments = 4, .results = 1, .baseNumber = -1, .rule = Rule::New},         // 505
    {.name = "DELETE_FRAGMENTS_IN_RADIUS", .arguments = 4, .results = 0, .baseNumber = -1, .rule = Rule::New},           // 506
    {.name = "DELETE_FRAGMENTS_FOR_OBJECT", .arguments = 1, .results = 0, .baseNumber = -1, .rule = Rule::New},          // 507
    {.name = "SET_CAMERA_AUTO_TRACK", .arguments = 2, .results = 0, .baseNumber = -1, .rule = Rule::New},                // 508
    {.name = "CREATURE_HELP_ON", .arguments = 0, .results = 1, .baseNumber = -1, .rule = Rule::New},                     // 509
    {.name = "CREATURE_CAN_LEARN", .arguments = 3, .results = 0, .baseNumber = -1, .rule = Rule::New},                   // 510
    {.name = "GET_OBJECT_HAND_POSITION", .arguments = 2, .results = 3, .baseNumber = -1, .rule = Rule::New},             // 511
    {.name = "CREATURE_SET_RIGHT_HAND_ONLY", .arguments = 2, .results = 0, .baseNumber = -1, .rule = Rule::New},         // 512
    {.name = "GAME_HOLD_WIDESCREEN", .arguments = 0, .results = 0, .baseNumber = -1, .rule = Rule::New},                 // 513
    {.name = "CREATURE_CREATE_YOUNG_WITH_KNOWLEDGE", .arguments = 5, .results = 1, .baseNumber = -1, .rule = Rule::New}, // 514
    {.name = "STOP_DIALOGUE_SOUND", .arguments = 0, .results = 0, .baseNumber = -1, .rule = Rule::New},                  // 515
    {.name = "GAME_THING_HIT_LAND", .arguments = 1, .results = 1, .baseNumber = -1, .rule = Rule::New},                  // 516
    {.name = "GET_LAST_OBJECT_WHICH_HIT_LAND", .arguments = 0, .results = 1, .baseNumber = -1, .rule = Rule::New},       // 517
    {.name = "CLEAR_HIT_LAND_OBJECT", .arguments = 0, .results = 0, .baseNumber = -1, .rule = Rule::New},                // 518
    {.name = "SET_DRAW_SCOREBOARD", .arguments = 1, .results = 0, .baseNumber = -1, .rule = Rule::New},                  // 519
    {.name = "GET_BRACELET_POSITION", .arguments = 1, .results = 3, .baseNumber = -1, .rule = Rule::New},                // 520
    {.name = "SET_FIGHT_LOCK", .arguments = 1, .results = 0, .baseNumber = -1, .rule = Rule::New},                       // 521
    {.name = "SET_VILLAGER_SOUND", .arguments = 1, .results = 0, .baseNumber = -1, .rule = Rule::New},                   // 522
    {.name = "CLEAR_SPELLS_ON_OBJECT", .arguments = 1, .results = 0, .baseNumber = -1, .rule = Rule::New},               // 523
    {.name = "ENABLE_OBJECT_IMMUNE_TO_SPELLS", .arguments = 2, .results = 0, .baseNumber = -1, .rule = Rule::New},       // 524
    {.name = "IS_OBJECT_IMMUNE_TO_SPELLS", .arguments = 1, .results = 1, .baseNumber = -1, .rule = Rule::New},           // 525
    {.name = "GET_OBJECT_OBJECT_LEASHED_TO", .arguments = 1, .results = 1, .baseNumber = -1, .rule = Rule::New},         // 526
    {.name = "SET_FIGHT_QUEUE_ONLY", .arguments = 1, .results = 0, .baseNumber = -1, .rule = Rule::New},                 // 527
});
static_assert(k_Table.size() == 528);

[[nodiscard]] lhvm::NativeFunction Named(lhvm::NativeFunction function, const Entry& entry)
{
	function.name = std::string(entry.name);
	return function;
}

} // namespace

std::span<const Entry> Table() noexcept
{
	return k_Table;
}

std::span<const uint32_t> NewFunctionsThatTakeControl() noexcept
{
	// THING_PLAY_ANIM, SET_SCRIPT_STATE_WITH_PARAMS and SET_DOLPHIN_MOVE have the flag in the table of Creature Isle
	static constexpr std::array<uint32_t, 3> k_Numbers = {456, 457, 488};
	return k_Numbers;
}

std::vector<lhvm::NativeFunction> Compose(std::span<const lhvm::NativeFunction> base, std::span<const Entry> table,
                                          const Makers& makers)
{
	std::vector<lhvm::NativeFunction> functions;
	functions.reserve(table.size());
	for (uint32_t number = 0; number < table.size(); ++number)
	{
		const auto& entry = table[number];
		const auto notDone = [&]() {
			return lhvm::NativeFunction(makers.notDone(number, entry), entry.arguments, entry.results, std::string(entry.name));
		};
		const bool hasBase = entry.baseNumber >= 0 && static_cast<size_t>(entry.baseNumber) < base.size();
		switch (entry.rule)
		{
		case Rule::Base:
			functions.push_back(hasBase ? Named(base[entry.baseNumber], entry) : notDone());
			break;
		case Rule::BaseWithTableCount:
			if (hasBase)
			{
				auto function = Named(base[entry.baseNumber], entry);
				function.stackIn = entry.arguments;
				functions.push_back(std::move(function));
			}
			else
			{
				functions.push_back(notDone());
			}
			break;
		case Rule::ExtraOnTop:
			if (hasBase && entry.arguments > base[entry.baseNumber].stackIn)
			{
				const auto& function = base[entry.baseNumber];
				const auto extra = static_cast<uint32_t>(entry.arguments - function.stackIn);
				functions.emplace_back(makers.extraOnTop(function, extra), entry.arguments, entry.results,
				                       std::string(entry.name));
			}
			else
			{
				functions.push_back(notDone());
			}
			break;
		case Rule::NotResearched:
			functions.push_back(notDone());
			break;
		case Rule::New:
		case Rule::Changed:
			if (auto work = makers.isle ? makers.isle(number) : std::nullopt; work.has_value())
			{
				functions.emplace_back(std::move(*work), entry.arguments, entry.results, std::string(entry.name));
			}
			else
			{
				functions.push_back(notDone());
			}
			break;
		}
	}
	return functions;
}

std::optional<uint32_t> BaseNumberOf(std::span<const Entry> table, uint32_t number) noexcept
{
	if (number >= table.size() || table[number].baseNumber < 0)
	{
		return std::nullopt;
	}
	return static_cast<uint32_t>(table[number].baseNumber);
}

} // namespace openblack::script::isle_natives
