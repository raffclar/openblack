file(GLOB_RECURSE OPENBLACK_SOURCES "${CMAKE_CURRENT_LIST_DIR}/*.cpp")
if (NOT ANDROID)
  list(REMOVE_ITEM OPENBLACK_SOURCES "${CMAKE_CURRENT_LIST_DIR}/main.cpp")
endif ()
file(GLOB_RECURSE OPENBLACK_HEADERS "${CMAKE_CURRENT_LIST_DIR}/*.h")
# The debug inspector's game side is built only with the option
if (NOT OPENBLACK_INSPECTOR)
  list(FILTER OPENBLACK_SOURCES EXCLUDE REGEX
       "/Inspector/|/InspectorSystem[.]cpp$"
  )
  list(FILTER OPENBLACK_HEADERS EXCLUDE REGEX
       "/Inspector/|/InspectorSystem[.]h$"
  )
endif ()
# Without the developer tools, the debug GUI has only the in-game editor, which only a staff player opens in a network
# game. The other debug windows are then not in the program, because no part of the program uses them.
# The trace of the synced random draws is a developer tool too.
if (NOT OPENBLACK_DEVELOPER_TOOLS)
  list(FILTER OPENBLACK_SOURCES EXCLUDE REGEX "/Common/DrawTrace[.]cpp$")
  list(FILTER OPENBLACK_HEADERS EXCLUDE REGEX "/Common/DrawTrace[.]h$")
  # The dump of the rows of the synced world is a developer tool
  list(FILTER OPENBLACK_SOURCES EXCLUDE REGEX "/Debug/RowDump[.]cpp$")
  list(FILTER OPENBLACK_HEADERS EXCLUDE REGEX "/Debug/RowDump[.]h$")
  # The world states that the tools write at a set turn are a developer tool
  list(FILTER OPENBLACK_SOURCES EXCLUDE REGEX
       "/Simulation/WorldStateAtTurn[.]cpp$"
  )
  list(FILTER OPENBLACK_HEADERS EXCLUDE REGEX
       "/Simulation/WorldStateAtTurn[.]h$"
  )
  # The testbed scenarios, their runner and the windows that play them are developer tools. The program then has a
  # scenario player that plays none (Debug/NoScenarioPlayer.cpp).
  set(OPENBLACK_TESTBED_FILES
      "/Debug/TestbedScenario[A-Za-z]*[.](cpp|h)$"
      "/Debug/Testbed(Crowd|GameStage|Multiplayer|DispenserGrid)[.](cpp|h)$"
      "/Debug/TestbedGameStageInterface[.]h$"
  )
  list(JOIN OPENBLACK_TESTBED_FILES "|" OPENBLACK_TESTBED_FILES)
  list(FILTER OPENBLACK_SOURCES EXCLUDE REGEX "${OPENBLACK_TESTBED_FILES}")
  list(FILTER OPENBLACK_HEADERS EXCLUDE REGEX "${OPENBLACK_TESTBED_FILES}")
endif ()
if (OPENBLACK_DEVELOPER_TOOLS)
  list(FILTER OPENBLACK_SOURCES EXCLUDE REGEX "/Debug/NoScenarioPlayer[.]cpp$")
endif ()
# The code that connects the game to a browser page is built only for the web
if (NOT EMSCRIPTEN)
  list(FILTER OPENBLACK_SOURCES EXCLUDE REGEX "/Web/")
  list(FILTER OPENBLACK_HEADERS EXCLUDE REGEX "/Web/")
endif ()
# The HTTPS client and the token stores of the desktop. The web build uses the fetch of the browser and its cookies.
if (EMSCRIPTEN)
  list(FILTER OPENBLACK_SOURCES EXCLUDE REGEX "/Online/Desktop/")
  list(FILTER OPENBLACK_HEADERS EXCLUDE REGEX "/Online/Desktop/")
endif ()
# The sockets, the TLS and the signatures of the game server. The game server is not in the web or Android builds.
if (EMSCRIPTEN OR ANDROID)
  list(FILTER OPENBLACK_SOURCES EXCLUDE REGEX "/Server/Desktop/")
  list(FILTER OPENBLACK_HEADERS EXCLUDE REGEX "/Server/Desktop/")
endif ()
# The web build can write the debug information of the game code to a file next to the build folder (not into it, so
# that the files of the page stay the only files that go to the players). The file has the build id of the WebAssembly,
# which the reports give to Sentry. Sentry needs only the function names and the source lines, so the compile keeps only
# the line tables. The full debug information (with the types and the variables) made the final link need about 25 GB of
# memory, more than the build machine of the deploy has.
if (EMSCRIPTEN AND OPENBLACK_WEB_DEBUG_INFO)
  set(OPENBLACK_WEB_DEBUG_FILE
      "${CMAKE_BINARY_DIR}/web-debug/openblack.debug.wasm"
  )
  add_compile_options(-gline-tables-only)
endif ()
# The reports to Sentry are built only with the option: through sentry-native on the desktop, and through the browser
# SDK of the page on the web
if (NOT OPENBLACK_SENTRY OR EMSCRIPTEN)
  list(FILTER OPENBLACK_SOURCES EXCLUDE REGEX "/Common/SentryErrorReports[.]cpp$")
  list(FILTER OPENBLACK_HEADERS EXCLUDE REGEX "/Common/SentryErrorReports[.]h$")
endif ()
if (NOT OPENBLACK_SENTRY OR NOT EMSCRIPTEN)
  list(FILTER OPENBLACK_SOURCES EXCLUDE REGEX
       "/Common/BrowserErrorReports[.]cpp$"
  )
  list(FILTER OPENBLACK_HEADERS EXCLUDE REGEX
       "/Common/BrowserErrorReports[.]h$"
  )
endif ()
if (APPLE)
  file(GLOB_RECURSE OPENBLACK_OBJC_SOURCES "${CMAKE_CURRENT_LIST_DIR}/*.mm")
  list(APPEND OPENBLACK_SOURCES "${OPENBLACK_OBJC_SOURCES}")
endif ()

# The systems are a static library of their own. The Debug objects of all sources together are bigger than the 4 GB that
# the librarian can hold in one library file, as every object has its own copy of the debug information.
set(OPENBLACK_ALL_SOURCES ${OPENBLACK_SOURCES})

# The game's library, openblack_lib, is the client: the renderer and the graphics library, the GUI, the audio device, the
# input, the windows, the videos, the debug windows, the editor and the inspector's game side. The first pattern gives
# these files, with no extension, so that the headers take the same rule as the sources. The second list gives the
# files in these folders that the world uses with no device: they are in the simulation. The list also gives the headers
# with no source that the simulation uses, such as the interfaces that the client makes and the world calls.
set(OPENBLACK_CLIENT_STEMS
    "/src/(Graphics|Gui|Windowing|Input|Video|Editor|Audio|Debug|Inspector|Web)/.*|/src/(Game|GameDetail|GameDrawnFrame|GameFirstStart|GameFlow|GameFrame|GameHand|GameInput|GameMenus|GameOnline|GameStartup|GameSession|GameSkirmish|GameView|LaunchSwitches|LocatorClient)|/src/Resources/GameAssets|/src/3D/Implementations/Ocean|/ECS/Systems/Implementations/RenderingSystem[A-Za-z]*|/ECS/Systems/LoadFinishSystemInterface|/ECS/Systems/Implementations/(GameAudioSystem|LoadFinishSystem|LoadingScreenSystem|OwnReportSystem|HandPressSystem|GameKeysSystem|ToolRunSystem)|/ECS/Systems/Implementations/(UnderwaterSystem|NightSkySystem|WaterWakeSystem|StreamWaterSystem|WindSystem)"
)
set(OPENBLACK_CLIENT_SOURCES ${OPENBLACK_SOURCES})
list(FILTER OPENBLACK_CLIENT_SOURCES INCLUDE REGEX
     "(${OPENBLACK_CLIENT_STEMS})[.](cpp|mm)$"
)
set(OPENBLACK_SIM_IN_CLIENT_FOLDERS
    "Audio/(MpegAudioDecoder|WavAudioDecoder|AudioDecoderInterface)"
    # EXPERIMENT (not for merge): the pure modules of the water experiment, which use no device
    "Graphics/(Atmosphere|SkyCalendar|NightSky|Underwater|Cumulonimbus|RealMoon|Stars|VolumetricFog|WaterClock|CloudLightning|UnderwaterStreams|UnderwaterTap|UnderwaterWake)"
    "Debug/(SimRun|SimChecks|ThreadCpuTime|TempleVillagersSurvey|RowDump|ComputerGodTimes|ComputerActions|BenchmarkRecorder|FightAutopilotRules|TestbedCrowd|TestbedDispenserGrid|TestbedMultiplayer|TestbedLobbySessions|TownMiracleRules|TownMiracles|TestbedScenarioRunner|NoScenarioPlayer|ScenarioPlayer|DebugGuiInterface|FightAutopilotInterface|TestbedGameStageInterface|TestbedHandSweep|StateHashWatch)"
    "Debug/TestbedScenario[A-Z][A-Za-z]*"
    "Editor/(EditorActions|EditorContext|EditorMath|EditorEntities|EditorNetworkEdits|EditorCreatureEdits|EditorCreatureActs|EditorPalette|EditorPlaceArchetype|EditorSelection|EditorOutline|EditorHistory|EditorPaths|EditorLandEdits|EditorMindLoads|EditorScriptActs|EditorScriptFiles|LandBrush|LandGenerator|LandGeneratorSession|LandSave)"
    "Editor/Scripts/(Decompiler|ScriptModel|LandScriptStepper)"
    "Graphics/(HandLight|LakeMirrorOptions|PixelCentres|InterfaceCreatures|MeshDetail|Moon|Sun|ViewFrustum|Texture2D|LandTexelFormat|VertexBuffer|IndexBuffer|Mesh|TextureSize|GraphicsDeviceInterface|DeviceDataGivers|BufferPages|BufferRun|PageRuns|GraphicsHandle|FilmSurface|ZSort|DrawOrder|FizzDrawOrder|ListedDrawOrder|HandReflection|InstanceListKey|ObjectTint|TempleHeartLook)"
    "Gui/(ChatControlsRules|MainLobbyChatRules|ScreenPixels|CinemaBars|ConditionsBoxRules|CustomMusicControlsRules|DialogKeyRules|EndGameBoxRules|EscapeKeyRules|GameFont|GameTexts|GodWindowRules|HandToolTipRules|HandToolTips|IncomingMessageStripRules|JoinOnlineEntry|LandThumbnail|LoadingScreenRules|LogoEffect|MenuBackdrop|MenuSettings|MultiplayerFrontEnd|MultiplayerFrontEndLobby|MultiplayerFrontEndRules|LobbyScreenRules|OnlineMapTexts|PauseText|PingDisplay|ScreenFade|ScreenFit|ScriptFade|ScriptTexts|SkirmishBoxRules|StartupRules|StatisticsBoxRules|TextDatabase|TextSpelling|TextEditRules|InputMethodRules|TextWrap|ToolTips|VillagerLabels|WorldTextDepth|WorldToolTipRules|WorldToolTips|DialogRect|SavingBoxRules)"
    "Input/(ControllerDevices|AltHeldPresses|HandButtonMessages|InjectedInput|InputLock|KeyBindings|KeyRebinding|GameActionMap|CursorFreeze|PointerSpeed|ScriptedMouse|ShortcutKeys|WindowPointer|NoInputDevice|GameActionMapInterface|InputDeviceInterface|BindableActions|LocalPlayer|PointerSettle|BoxKeyboard|KeyBuffer|MouseMotion|PlatformKeys|DeveloperKeys|PointerButtons|HandPointer|MouseWheel|MouseClicks|FocusLoss|TypedQueue)"
    "Windowing/(WindowFit|WindowPixels|WindowingInterface)"
    "Video/(FilmCreature|FilmEffects|FrameQueue|VideoRules|FallingSpellAudio|StillPicture)"
    "Inspector/(CameraControl|ComponentReflection|EditProviders|EntityDescription|FightAutopilot|FightProviders|GameControls|GameInput|GameProvider[A-Za-z]*|GameWorldEdit|GuiControl|InputControl|LevelControl|RegistryProviders|RunControl|ScriptControl|ServerProviders|SimRecorder|StartupBoxInput|SystemProviders|WorldProviders|GameSeamInterface)"
    "Web/(WebPointer|FetchHttpClient|BrowserWebSocketClient|IndexedDbMapStore|PageSiteSession|ProfileWriteNotice)"
    # EXPERIMENT (not for merge): the pure modules of the day sky
    "Graphics/(DaySky|DaySkyFrame|SolarEclipse)"
)
list(JOIN OPENBLACK_SIM_IN_CLIENT_FOLDERS "|" OPENBLACK_SIM_IN_CLIENT_FOLDERS)
list(FILTER OPENBLACK_CLIENT_SOURCES EXCLUDE REGEX
     "/src/(${OPENBLACK_SIM_IN_CLIENT_FOLDERS})[.](cpp|mm)$"
)
# The files in the folders of the simulation that only the game uses: they show a message box of the system or open a
# page in the browser of the system
set(OPENBLACK_CLIENT_IN_SIM_FOLDERS "Common/FatalMessage" "Common/DebugDownload"
                                    "Online/OpenPage"
)
list(JOIN OPENBLACK_CLIENT_IN_SIM_FOLDERS "|" OPENBLACK_CLIENT_IN_SIM_FOLDERS)
set(OPENBLACK_CLIENT_IN_SIM_SOURCES ${OPENBLACK_SOURCES})
list(FILTER OPENBLACK_CLIENT_IN_SIM_SOURCES INCLUDE REGEX
     "/src/(${OPENBLACK_CLIENT_IN_SIM_FOLDERS})[.](cpp|mm)$"
)
list(APPEND OPENBLACK_CLIENT_SOURCES ${OPENBLACK_CLIENT_IN_SIM_SOURCES})

# The library of the devices that use no hardware, openblack_headless: the renderer that draws nothing, the audio that
# plays nothing, and the sound requests of the world that go to the audio. The game and the dedicated server both link
# it. The simulation does not use it: the server gives these devices to the simulation when it starts.
set(OPENBLACK_HEADLESS_FILES "Audio/GameSoundRequests" "LocatorHeadless"
                             "Server/ServerRun"
)
list(JOIN OPENBLACK_HEADLESS_FILES "|" OPENBLACK_HEADLESS_FILES)
set(OPENBLACK_HEADLESS_SOURCES ${OPENBLACK_SOURCES})
list(FILTER OPENBLACK_HEADLESS_SOURCES INCLUDE REGEX
     "/src/(${OPENBLACK_HEADLESS_FILES})[.]cpp$"
)
list(REMOVE_ITEM OPENBLACK_CLIENT_SOURCES ${OPENBLACK_HEADLESS_SOURCES})

# The simulation library, openblack_sim, has the world that the game and the dedicated server (apps/openblack-server)
# share: the ECS and its components, the turn, the script machine, the physics, the creatures' minds, the land's data,
# the resources with no device and the save. The systems library is the systems part of it. The simulation does not use
# the game's library, so the dedicated server links neither the graphics library nor the renderer.
set(OPENBLACK_SYSTEM_SOURCES ${OPENBLACK_SOURCES})
list(FILTER OPENBLACK_SYSTEM_SOURCES INCLUDE REGEX "/ECS/Systems/")
list(REMOVE_ITEM OPENBLACK_SYSTEM_SOURCES ${OPENBLACK_CLIENT_SOURCES})
set(OPENBLACK_SIM_SOURCES ${OPENBLACK_SOURCES})
list(REMOVE_ITEM OPENBLACK_SIM_SOURCES ${OPENBLACK_CLIENT_SOURCES}
     ${OPENBLACK_SYSTEM_SOURCES} ${OPENBLACK_HEADLESS_SOURCES}
)
# The MSVC librarian cannot make a static library that is larger than 4 GB, and each object of a Debug build keeps its
# own debug information. For this reason, the simulation is in more than one static library. The reflection library has
# the reflection of the components (src/ECS/Reflection). The debug library has the debug tools and the inspector
# (src/Debug and src/Inspector). The creature systems library has the systems of the creatures. These libraries are
# parts of the simulation, as the systems library is.
set(OPENBLACK_REFLECTION_SOURCES ${OPENBLACK_SIM_SOURCES})
list(FILTER OPENBLACK_REFLECTION_SOURCES INCLUDE REGEX "/src/ECS/Reflection/")
set(OPENBLACK_SIM_DEBUG_SOURCES ${OPENBLACK_SIM_SOURCES})
list(FILTER OPENBLACK_SIM_DEBUG_SOURCES INCLUDE REGEX "/src/(Debug|Inspector)/")
list(REMOVE_ITEM OPENBLACK_SIM_SOURCES ${OPENBLACK_REFLECTION_SOURCES}
     ${OPENBLACK_SIM_DEBUG_SOURCES}
)
set(OPENBLACK_CREATURE_SYSTEM_SOURCES ${OPENBLACK_SYSTEM_SOURCES})
list(FILTER OPENBLACK_CREATURE_SYSTEM_SOURCES INCLUDE REGEX
     "/ECS/Systems/Implementations/Creature[^/]*$"
)
list(REMOVE_ITEM OPENBLACK_SYSTEM_SOURCES ${OPENBLACK_CREATURE_SYSTEM_SOURCES})

# No file of the simulation includes a header of the client or of the devices with no hardware. The check reads the
# includes of all the files of the simulation, also the files that this platform does not build. It runs at each
# configure step, and ctest runs it again as test_sim_includes.
set(OPENBLACK_SIM_INCLUDES_CONFIG ${CMAKE_BINARY_DIR}/SimIncludesConfig.cmake)
file(
  WRITE ${OPENBLACK_SIM_INCLUDES_CONFIG}
  "set(SOURCE_DIR \"${CMAKE_CURRENT_LIST_DIR}\")
set(CLIENT_STEMS \"${OPENBLACK_CLIENT_STEMS}\")
set(SIM_IN_CLIENT \"${OPENBLACK_SIM_IN_CLIENT_FOLDERS}\")
set(CLIENT_IN_SIM \"${OPENBLACK_CLIENT_IN_SIM_FOLDERS}\")
set(HEADLESS \"${OPENBLACK_HEADLESS_FILES}\")
"
)
include(${CMAKE_SOURCE_DIR}/CMakeModules/CheckSimIncludes.cmake)
openblack_check_sim_includes(${OPENBLACK_SIM_INCLUDES_CONFIG})
if (NOT ANDROID)
  set(OPENBLACK_SOURCES ${OPENBLACK_CLIENT_SOURCES})
endif ()

set(OPENBLACK_RC ${CMAKE_SOURCE_DIR}/assets/resource/icon/openblack.rc)

file(GLOB OPENBLACK_IMGUI_VS_SHADERS
     "${CMAKE_SOURCE_DIR}/assets/shaders/imgui/vs_*.sc"
)
file(GLOB OPENBLACK_IMGUI_FS_SHADERS
     "${CMAKE_SOURCE_DIR}/assets/shaders/imgui/fs_*.sc"
)
include(ShaderCompile)

openblack_compile_shaders(
  TYPE VERTEX
  SHADERS ${OPENBLACK_IMGUI_VS_SHADERS}
  VARYING_DEF ${CMAKE_SOURCE_DIR}/assets/shaders/imgui/varying.def.sc
  OUTPUT_DIR ${CMAKE_BINARY_DIR}/include/generated/shaders/imgui
  OUT_FILES_VAR OPENBLACK_IMGUI_VS_SHADER_HEADERS
)
openblack_compile_shaders(
  TYPE FRAGMENT
  SHADERS ${OPENBLACK_IMGUI_FS_SHADERS}
  VARYING_DEF ${CMAKE_SOURCE_DIR}/assets/shaders/imgui/varying.def.sc
  OUTPUT_DIR ${CMAKE_BINARY_DIR}/include/generated/shaders/imgui
  OUT_FILES_VAR OPENBLACK_IMGUI_FS_SHADER_HEADERS
)

file(GLOB OPENBLACK_VERTEX_SHADERS "${CMAKE_SOURCE_DIR}/assets/shaders/vs_*.sc")
file(GLOB OPENBLACK_FRAGMENT_SHADERS
     "${CMAKE_SOURCE_DIR}/assets/shaders/fs_*.sc"
)
file(GLOB OPENBLACK_VARYING_DEF_FILE
     "${CMAKE_SOURCE_DIR}/assets/shaders/varying.def.sc"
)

openblack_compile_shaders(
  TYPE VERTEX
  SHADERS ${OPENBLACK_VERTEX_SHADERS}
  VARYING_DEF ${OPENBLACK_VARYING_DEF_FILE}
  OUTPUT_DIR ${CMAKE_BINARY_DIR}/include/generated/shaders
  OUT_FILES_VAR OPENBLACK_VERTEX_SHADER_HEADERS
)
openblack_compile_shaders(
  TYPE FRAGMENT
  SHADERS ${OPENBLACK_FRAGMENT_SHADERS}
  VARYING_DEF ${OPENBLACK_VARYING_DEF_FILE}
  OUTPUT_DIR ${CMAKE_BINARY_DIR}/include/generated/shaders
  OUT_FILES_VAR OPENBLACK_FRAGMENT_SHADER_HEADERS
)

list(APPEND OPENBLACK_SHADERS ${OPENBLACK_IMGUI_VS_SHADERS})
list(APPEND OPENBLACK_SHADERS ${OPENBLACK_IMGUI_FS_SHADERS})
list(APPEND OPENBLACK_SHADERS
     ${CMAKE_SOURCE_DIR}/assets/shaders/imgui/varying.def.sc
)
list(APPEND OPENBLACK_SHADERS ${OPENBLACK_VERTEX_SHADERS})
list(APPEND OPENBLACK_SHADERS ${OPENBLACK_FRAGMENT_SHADERS})
list(APPEND OPENBLACK_SHADERS ${OPENBLACK_VARYING_DEF_FILE})

if (ANDROID)
  add_library(openblack_lib SHARED)
  set_target_properties(
    openblack_lib PROPERTIES LIBRARY_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/bin
  )
else ()
  add_library(openblack_lib STATIC)
endif ()

target_sources(
  openblack_lib
  PRIVATE ${OPENBLACK_SOURCES}
          ${OPENBLACK_HEADERS}
          ${OPENBLACK_RC}
          ${OPENBLACK_SHADERS}
          ${OPENBLACK_VERTEX_SHADERS}
          ${OPENBLACK_FRAGMENT_SHADERS}
          ${OPENBLACK_VARYING_DEF_FILE}
          # Compiled shaders, built before the sources that embed them
          ${OPENBLACK_IMGUI_VS_SHADER_HEADERS}
          ${OPENBLACK_IMGUI_FS_SHADER_HEADERS}
          ${OPENBLACK_VERTEX_SHADER_HEADERS}
          ${OPENBLACK_FRAGMENT_SHADER_HEADERS}
)
set_target_properties(openblack_lib PROPERTIES LINKER_LANGUAGE CXX)

# The script API's natives that are still stubs, which the editor's Scripts panel shows
set(OPENBLACK_UNIMPLEMENTED_NATIVES
    ${CMAKE_BINARY_DIR}/include/generated/scripting/UnimplementedNatives.h
)
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/include/generated/scripting)
file(GLOB OPENBLACK_SCRIPT_NATIVE_SOURCES ${CMAKE_CURRENT_LIST_DIR}/CHLApi.cpp
     ${CMAKE_CURRENT_LIST_DIR}/CHLApi/*.cpp
)
add_custom_command(
  OUTPUT ${OPENBLACK_UNIMPLEMENTED_NATIVES}
  COMMAND
    ${CMAKE_COMMAND} -DSOURCE=${CMAKE_CURRENT_LIST_DIR}/CHLApi.cpp
    -DOUTPUT=${OPENBLACK_UNIMPLEMENTED_NATIVES} -P
    ${CMAKE_SOURCE_DIR}/CMakeModules/GenerateUnimplementedNatives.cmake
  DEPENDS ${OPENBLACK_SCRIPT_NATIVE_SOURCES}
          ${CMAKE_SOURCE_DIR}/CMakeModules/GenerateUnimplementedNatives.cmake
  COMMENT "Listing the script API's unwritten natives"
)
target_sources(openblack_lib PRIVATE ${OPENBLACK_UNIMPLEMENTED_NATIVES})

# The version of the build: the project's semantic version and the git commit
# of the sources. The script runs at each build and changes the file only when
# the commit changes.
set(OPENBLACK_BUILD_VERSION_SOURCE
    ${CMAKE_BINARY_DIR}/include/generated/BuildVersion.cpp
)
set(OPENBLACK_BUILD_VERSION_COMMAND
    ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
    -DOUTPUT=${OPENBLACK_BUILD_VERSION_SOURCE} -DVERSION=${PROJECT_VERSION} -P
    ${CMAKE_SOURCE_DIR}/CMakeModules/WriteBuildVersion.cmake
)
execute_process(COMMAND ${OPENBLACK_BUILD_VERSION_COMMAND})
add_custom_target(
  openblack_build_version
  COMMAND ${OPENBLACK_BUILD_VERSION_COMMAND}
  BYPRODUCTS ${OPENBLACK_BUILD_VERSION_SOURCE}
  COMMENT "Writing the build version"
  VERBATIM
)
target_sources(openblack_lib PRIVATE ${OPENBLACK_BUILD_VERSION_SOURCE})
add_dependencies(openblack_lib openblack_build_version)

target_include_directories(
  openblack_lib
  PUBLIC ${CMAKE_CURRENT_LIST_DIR}
         ${CMAKE_BINARY_DIR}/include # For shaders and other bin2c
         ${Stb_INCLUDE_DIR} ${DRLIBS_INCLUDE_DIRS}
)
# The game's videos: the container is always read, so that a build without the decoder keeps their timing
target_link_libraries(openblack_lib PUBLIC bink)
# Videos decode their frames on a thread of their own
find_package(Threads REQUIRED)
target_link_libraries(openblack_lib PUBLIC Threads::Threads)
if (OPENBLACK_BINK_DECODER)
  target_compile_definitions(openblack_lib PUBLIC OPENBLACK_BINK_DECODER)
endif ()
target_link_libraries(
  openblack_lib
  PRIVATE "$<$<CXX_COMPILER_ID:MSVC>:-SAFESEH:NO>"
          l3d
          cam
          edt
          exc
          dance
          hnd
          pack
          lnd
          landgen
          anm
          glw
          morph
          helpdude
          psys
          physconst
          sas
          gestures
          rawimage
          helpstats
          creaturehtml
          lhp
          onlinemap
          imgui::imgui
          imgui_user
          ScriptLibrary
          lhvmdecompiler
          lhvmcompiler
          glm::glm
          EnTT::EnTT
          bgfx::bgfx
          OpenAL::OpenAL
          minizip::minizip
  PUBLIC spdlog::spdlog
         # The JSON shapes of the lobby's API are part of the lobby client
         lobbyapi
         # The settings file of this computer
         computersettings
         # The language file of the creature upload tool
         creatureuploadcfg
         # The mind file's types are part of the creature mind component
         creaturemind
         # The saved game's files are part of the saved game component
         gamesave
)
target_include_directories(openblack_lib PRIVATE ${CXXOPTS_INCLUDE_DIRS})
if (EMSCRIPTEN)
  # The user folder of the web build is a back end of the WebAssembly file system of Emscripten. It needs the headers of
  # that file system, which are not in the public headers of Emscripten.
  target_include_directories(
    openblack_lib PRIVATE "${EMSCRIPTEN_ROOT_PATH}/system/lib/wasmfs"
  )
endif ()

if (OPENBLACK_SENTRY)
  # The error and crash reports. The simulation libraries take this link and the definition, so the game server has
  # them too.
  if (NOT EMSCRIPTEN)
    target_link_libraries(openblack_lib PRIVATE sentry::sentry)
  endif ()
  target_compile_definitions(openblack_lib PUBLIC OPENBLACK_SENTRY)
endif ()

if (NOT EMSCRIPTEN)
  # The HTTPS client of the desktop: libcurl with OpenSSL, for TLS 1.3 and its cipher suites on every platform
  find_package(CURL CONFIG REQUIRED)
  target_link_libraries(openblack_lib PRIVATE CURL::libcurl)
  if (NOT ANDROID)
    # The game server's WebSocket listener with TLS, and the Ed25519 check of the lobby's join tickets
    find_package(OpenSSL REQUIRED)
    target_link_libraries(openblack_lib PRIVATE OpenSSL::SSL OpenSSL::Crypto)
    if (WIN32)
      # The sockets, and the list of network interfaces for the search of the
      # local network
      target_link_libraries(openblack_lib PRIVATE ws2_32 iphlpapi)
    endif ()
  endif ()
  if (WIN32)
    # The data protection of Windows encrypts the refresh token of the lobby
    target_link_libraries(openblack_lib PRIVATE crypt32)
  elseif (APPLE)
    # The keychain keeps the refresh token of the lobby
    target_link_libraries(
      openblack_lib PRIVATE "-framework Security" "-framework CoreFoundation"
    )
  elseif (UNIX AND NOT ANDROID)
    # The secret service keeps the refresh token of the lobby, when libsecret is on the system
    find_package(PkgConfig QUIET)
    if (PKG_CONFIG_FOUND)
      pkg_check_modules(LIBSECRET QUIET IMPORTED_TARGET libsecret-1)
    endif ()
    if (LIBSECRET_FOUND)
      target_link_libraries(openblack_lib PRIVATE PkgConfig::LIBSECRET)
      target_compile_definitions(
        openblack_lib PRIVATE OPENBLACK_HAVE_LIBSECRET
      )
    else ()
      message(
        STATUS
          "libsecret not found: the lobby session is not kept between runs"
      )
    endif ()
  endif ()
endif ()

if (WIN32)
  # The crash handler's stack traces and minidumps
  target_link_libraries(openblack_lib PRIVATE dbghelp)
  # The shell's file dialogs
  target_link_libraries(openblack_lib PRIVATE ole32 shell32 uuid)
endif ()

if (OPENBLACK_CLANG_TIDY_CHECKS)
  if (CLANG_TIDY)
    if (MSVC)
      # as for now, /EHsc has to be passed manually to clang-tidy
      # see https://gitlab.kitware.com/cmake/cmake/-/issues/20512
      set_target_properties(
        openblack_lib PROPERTIES CXX_CLANG_TIDY
                                 "${CLANG_TIDY};--extra-arg=/EHsc"
      )
    else ()
      set_target_properties(
        openblack_lib PROPERTIES CXX_CLANG_TIDY ${CLANG_TIDY}
      )
    endif ()
  else ()
    message("Clang-tidy checks requested but unavailable")
  endif ()
endif ()

if (ANDROID)
  target_link_libraries(openblack_lib PRIVATE EGL)
elseif (UNIX)
  find_library(WAYLAND wayland-egl)
  if (WAYLAND)
    target_link_libraries(openblack_lib PRIVATE ${WAYLAND})
  endif ()
endif ()

if (VCPKG_TARGET_ANDROID)
  # openblack_lib need to forward the JNI exports from SDL2 so the Activity can start main
  target_link_libraries(
    openblack_lib PUBLIC -Wl,--whole-archive SDL2::SDL2 -Wl,--no-whole-archive
  )
else ()
  target_link_libraries(
    openblack_lib
    PUBLIC $<TARGET_NAME_IF_EXISTS:SDL2::SDL2main>
           $<IF:$<TARGET_EXISTS:SDL2::SDL2>,SDL2::SDL2,SDL2::SDL2-static>
  )
endif ()

if (OPENBLACK_INSPECTOR)
  target_link_libraries(openblack_lib PUBLIC inspector)
  target_compile_definitions(openblack_lib PUBLIC OPENBLACK_INSPECTOR)
  # The worktree the game is built from, which the inspector names it by wherever the build lives
  target_compile_definitions(
    openblack_lib PRIVATE OPENBLACK_BUILT_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
  )
  # The running game tells tools how it was built
  target_compile_definitions(
    openblack_lib PRIVATE OPENBLACK_BUILD_TYPE="$<CONFIG>"
  )
endif ()

# The library's headers do their maths left-handed in radians, so everything that includes them must too: glm's inline
# functions built either way in one program would leave the linker to pick one at random
target_compile_definitions(
  openblack_lib
  PUBLIC "GLM_FORCE_LEFT_HANDED" "GLM_FORCE_RADIANS"
  PRIVATE
    "GLM_ENABLE_EXPERIMENTAL"
    # "IMGUI_DISABLE_OBSOLETE_FUNCTIONS"
    # Compile-time optimize out log messages (debug level if debug, else info)
    "SPDLOG_ACTIVE_LEVEL=$<IF:$<CONFIG:DEBUG>,SPDLOG_LEVEL_DEBUG,SPDLOG_LEVEL_INFO>"
    # Suppress WinMain() and main hijacking, provided by SDL
    "SDL_MAIN_HANDLED"
  PUBLIC "$<$<CONFIG:DEBUG>:OPENBLACK_DEBUG>"
)

if (MSVC)
  target_compile_definitions(
    openblack_lib
    PRIVATE
      # Get rid of useless crud from windows.h
      NOMINMAX
      WIN32_LEAN_AND_MEAN
      # disable CRT warnings on windows cause they're annoying as shit and we use C
      # functions everywhere
      _CRT_SECURE_NO_WARNINGS
  )

  target_compile_options(
    openblack_lib
    PRIVATE
      # Level 4 warnings
      /W4
      # Disable nonstandard extension used: nameless struct/union from glm
      /wd4201
      # Multi-threaded
      /MP
      # Enables stricter C++ standards conformance checks
      /permissive-
      # Set correct version of c++
      /Zc:__cplusplus
      # Use utf-8 for std::print and fmt/spdlog
      /utf-8
      # The service locator makes every system and resource cache, more sections than an object file holds
      /bigobj
  )

  if (OPENBLACK_WARNINGS_AS_ERRORS)
    target_compile_options(openblack_lib PRIVATE /WX)
  endif ()
else ()
  target_compile_options(
    openblack_lib
    PRIVATE -Wall
            -Wextra
            -pedantic
            -Wno-unused-private-field
            -Wno-unused-variable
            -Wno-unused-parameter
            # stb_image_write.h
            -Wno-missing-field-initializers
            -Wno-deprecated-declarations
  )

  if (OPENBLACK_TRACE_TIME AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(openblack_lib PRIVATE -ftime-trace)
  endif ()
  if (OPENBLACK_WARNINGS_AS_ERRORS)
    target_compile_options(openblack_lib PRIVATE -Werror)
  endif ()
endif ()

# Each float operation of the game's logic must round one time, as the game's FPU did. Fused multiply-add rounds two
# operations one time, so these options stop it in the game, its library and the tests (see Common/X87.h).
target_compile_options(
  openblack_lib
  PUBLIC "$<IF:$<CXX_COMPILER_ID:MSVC>,/fp:precise,-ffp-contract=off>"
)

# The simulation libraries (the simulation, its systems, its creature systems, its reflection and its debug tools) are
# built with the same options as the game's library: they take each build property of that library, so a property added
# above reaches all of them. They link the same libraries as the game's library, but not the graphics library, the
# window system (SDL), the debug windows (Dear ImGui), the audio device (OpenAL) or the game's library itself. The
# simulation libraries use each other's symbols, which static libraries may do; the game's library uses them, and they
# do not use it.
if (NOT ANDROID)
  # The libraries of the client only, and a pattern for the window system, which the game's library links by a
  # generator expression
  set(OPENBLACK_CLIENT_ONLY_LIBRARIES bgfx::bgfx imgui::imgui imgui_user
                                      OpenAL::OpenAL
  )
  set(OPENBLACK_CLIENT_ONLY_PATTERN "SDL2::")
  add_library(openblack_systems STATIC ${OPENBLACK_SYSTEM_SOURCES})
  add_library(openblack_sim STATIC ${OPENBLACK_SIM_SOURCES})
  add_library(openblack_reflection STATIC ${OPENBLACK_REFLECTION_SOURCES})
  add_library(openblack_sim_debug STATIC ${OPENBLACK_SIM_DEBUG_SOURCES})
  add_library(
    openblack_creature_systems STATIC ${OPENBLACK_CREATURE_SYSTEM_SOURCES}
  )
  set(OPENBLACK_SIM_LIBRARIES
      openblack_sim openblack_systems openblack_creature_systems
      openblack_reflection openblack_sim_debug
  )
  add_library(openblack_headless STATIC ${OPENBLACK_HEADLESS_SOURCES})
  # The version of the build is a part of the simulation: the server and the game both write it
  get_target_property(OPENBLACK_LIB_SOURCES openblack_lib SOURCES)
  list(REMOVE_ITEM OPENBLACK_LIB_SOURCES ${OPENBLACK_BUILD_VERSION_SOURCE})
  set_property(TARGET openblack_lib PROPERTY SOURCES ${OPENBLACK_LIB_SOURCES})
  target_sources(openblack_sim PRIVATE ${OPENBLACK_BUILD_VERSION_SOURCE})
  add_dependencies(openblack_sim openblack_build_version)
  # The DSN of the build goes only into a file of the build folder, so that no command line and no file of the
  # repository holds it
  if (OPENBLACK_SENTRY)
    set(OPENBLACK_SENTRY_DSN_SOURCE
        ${CMAKE_BINARY_DIR}/include/generated/SentryBuildDsn.cpp
    )
    configure_file(
      ${CMAKE_SOURCE_DIR}/CMakeModules/SentryBuildDsn.cpp.in
      ${OPENBLACK_SENTRY_DSN_SOURCE} @ONLY
    )
    target_sources(openblack_sim PRIVATE ${OPENBLACK_SENTRY_DSN_SOURCE})
  endif ()
  foreach (target ${OPENBLACK_SIM_LIBRARIES} openblack_headless)
    foreach (
      property
      COMPILE_DEFINITIONS
      COMPILE_OPTIONS
      INCLUDE_DIRECTORIES
      INTERFACE_COMPILE_DEFINITIONS
      INTERFACE_COMPILE_OPTIONS
      INTERFACE_INCLUDE_DIRECTORIES
      LINKER_LANGUAGE
      CXX_CLANG_TIDY
    )
      get_target_property(value openblack_lib ${property})
      if (value)
        set_property(TARGET ${target} PROPERTY ${property} "${value}")
      endif ()
    endforeach ()
    get_target_property(libraries openblack_lib LINK_LIBRARIES)
    list(REMOVE_ITEM libraries ${OPENBLACK_CLIENT_ONLY_LIBRARIES})
    list(FILTER libraries EXCLUDE REGEX "${OPENBLACK_CLIENT_ONLY_PATTERN}")
    target_link_libraries(${target} PUBLIC ${libraries})
  endforeach ()
  # The simulation uses the types and the key codes of the window system and the types of the audio device in its
  # headers, but not the libraries: it takes their include folders and definitions, and links none of them. The world
  # reaches the input of the window system through input::InputDeviceInterface, and the sounds through
  # audio::SoundRequestInterface.
  add_library(openblack_client_headers INTERFACE)
  set(OPENBLACK_SDL_TARGET SDL2::SDL2)
  if (NOT TARGET SDL2::SDL2)
    set(OPENBLACK_SDL_TARGET SDL2::SDL2-static)
  endif ()
  foreach (part ${OPENBLACK_SDL_TARGET} OpenAL::OpenAL)
    if (TARGET ${part})
      target_include_directories(
        openblack_client_headers
        INTERFACE $<TARGET_PROPERTY:${part},INTERFACE_INCLUDE_DIRECTORIES>
      )
      target_compile_definitions(
        openblack_client_headers
        INTERFACE $<TARGET_PROPERTY:${part},INTERFACE_COMPILE_DEFINITIONS>
      )
    endif ()
  endforeach ()
  foreach (target ${OPENBLACK_SIM_LIBRARIES} openblack_headless)
    target_link_libraries(${target} PUBLIC openblack_client_headers)
  endforeach ()
  if (APPLE)
    # The folder of the user's data comes from the application support folder of Foundation
    target_link_libraries(openblack_sim PUBLIC "-framework Foundation")
  endif ()
  # The simulation uses no header of the graphics library: it has the include folders of neither the library nor its two
  # parts. The world reaches the device through graphics::GraphicsDeviceInterface, with its own handles and flags.
  # Each simulation library links all the other simulation libraries, so a target that links one of them links all.
  foreach (target ${OPENBLACK_SIM_LIBRARIES})
    set(others ${OPENBLACK_SIM_LIBRARIES})
    list(REMOVE_ITEM others ${target})
    target_link_libraries(${target} PUBLIC ${others})
  endforeach ()
  target_link_libraries(openblack_headless PUBLIC ${OPENBLACK_SIM_LIBRARIES})
  target_link_libraries(
    openblack_lib PUBLIC openblack_headless ${OPENBLACK_SIM_LIBRARIES}
  )
  # A linker that reads each static library one time (GNU ld) finds the symbols of the simulation libraries only if the
  # link line names them again. MSVC's linker and LLVM's lld look through each library again by themselves.
  set_property(
    TARGET ${OPENBLACK_SIM_LIBRARIES} PROPERTY LINK_INTERFACE_MULTIPLICITY 4
  )
endif ()

set_property(
  DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT openblack
)
source_group(
  TREE ${CMAKE_CURRENT_LIST_DIR} FILES ${OPENBLACK_ALL_SOURCES}
                                       ${OPENBLACK_HEADERS}
)

foreach (SHADER ${OPENBLACK_SHADERS})
  source_group("Shaders" FILES "${SHADER}")
endforeach ()

if (ANDROID)
  add_library(openblack ALIAS openblack_lib)
else ()
  add_executable(openblack main.cpp)
  # The game is the simulation library and the game's own library
  target_link_libraries(openblack PRIVATE openblack_sim openblack_lib)

  # The openblack commit of the build goes into version.txt next to the game, at each build (see
  # CMakeModules/WriteVersionFile.cmake). The game and the web page read it.
  find_package(Git QUIET)
  get_property(OPENBLACK_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
  if (OPENBLACK_MULTI_CONFIG)
    set(OPENBLACK_VERSION_FILE
        "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/$<CONFIG>/version.txt"
    )
  else ()
    set(OPENBLACK_VERSION_FILE "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/version.txt")
  endif ()
  add_custom_target(
    openblack_version_file
    COMMAND
      ${CMAKE_COMMAND} -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
      -DOUTPUT=${OPENBLACK_VERSION_FILE} -DGIT_EXECUTABLE=${GIT_EXECUTABLE} -P
      ${CMAKE_SOURCE_DIR}/CMakeModules/WriteVersionFile.cmake
    COMMENT "Write the openblack commit into version.txt"
    VERBATIM
  )
  add_dependencies(openblack openblack_version_file)
  openblack_copy_crashpad_handler(openblack)

  if (WIN32 OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # The zip of the desktop game that the site gives at /downloads/, and its SHA-256 (tools/deploy/package_desktop.py).
    # It is not part of the normal build: "cmake --build <folder> --target openblack_desktop_zip --config Release". The
    # result is in <build folder>/desktop-package/<config>. Windows uses the preset msvc-17-vcpkg-shipping, Linux the
    # preset ninja-multi-vcpkg-shipping.
    if (WIN32)
      set(OPENBLACK_DESKTOP_OS windows)
    else ()
      set(OPENBLACK_DESKTOP_OS linux)
    endif ()
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if (Python3_Interpreter_FOUND)
      set(OPENBLACK_VCPKG_INSTALLED_ARGUMENT "")
      if (VCPKG_INSTALLED_DIR)
        set(OPENBLACK_VCPKG_INSTALLED_ARGUMENT --vcpkg-installed
                                               "${VCPKG_INSTALLED_DIR}"
        )
      endif ()
      add_custom_target(
        openblack_desktop_zip
        COMMAND
          ${Python3_EXECUTABLE} -I
          ${CMAKE_SOURCE_DIR}/tools/deploy/package_desktop.py --build-dir
          $<TARGET_FILE_DIR:openblack> --out-dir
          ${CMAKE_BINARY_DIR}/desktop-package/$<CONFIG> --license
          ${CMAKE_SOURCE_DIR}/license ${OPENBLACK_VCPKG_INSTALLED_ARGUMENT} --os
          ${OPENBLACK_DESKTOP_OS}
        DEPENDS openblack
        COMMENT "Pack the desktop game into openblack-${OPENBLACK_DESKTOP_OS}-x64.zip"
        VERBATIM
      )
    endif ()
  endif ()

  if (MSVC)
    # Debug builds create a debug console
    set_target_properties(
      openblack PROPERTIES LINK_FLAGS_DEBUG "/SUBSYSTEM:CONSOLE"
    )
    set_target_properties(
      openblack PROPERTIES LINK_FLAGS_RELWITHDEBINFO "/SUBSYSTEM:CONSOLE"
    )
    target_compile_definitions(openblack PRIVATE $<$<CONFIG:DEBUG>:_CONSOLE>)

    # Release builds also have a console, for now..
    set_target_properties(
      openblack PROPERTIES LINK_FLAGS_RELEASE "/SUBSYSTEM:CONSOLE"
    )
    set_target_properties(
      openblack PROPERTIES COMPILE_DEFINITIONS_RELEASE "CONSOLE"
    )
    set_target_properties(
      openblack PROPERTIES LINK_FLAGS_MINSIZEREL "/SUBSYSTEM:CONSOLE"
    )
  endif ()

  if (EMSCRIPTEN)
    # The web build. The game runs on a worker thread of its own (PROXY_TO_PTHREAD), so its loops that wait, its threads
    # and its file reads that wait work as on the desktop. The main thread of the page only gives the input to the game
    # and shows the canvas. The game draws into the canvas with WebGPU, or with WebGL 2 when the browser has no WebGPU.
    #
    # JSPI lets the game thread wait for the browser in the middle of its code: WebGPU gives the adapter, the device and
    # the texture reads only when the thread gives control back to the browser. The game thread also waits for the
    # browser after each frame (see src/Web/WebPlatform.cpp).
    #
    # The page makes the workers for the game threads at the start (PTHREAD_POOL_SIZE). When the game needs one thread
    # more than this set, the page makes a new worker, and the new worker loads the program again from the site. Thus the
    # page makes one worker for each thread that the game can run at one time. The list of these threads is in
    # src/Common/WebThreadBudget.h, and the build stops when the list has more threads than the workers.
    #
    # The only part of the build that sends data over the network is the lobby client. It uses the fetch of the browser
    # (FETCH) for paths on the origin of the page only. There is no emrun and no file that the page loads before the
    # game starts. The page gives the user's game folder from the disk (see web/page).
    target_link_options(
      openblack
      PRIVATE
      -pthread
      -fwasm-exceptions
      -sWASM_LEGACY_EXCEPTIONS=0
      -sWASMFS=1
      -sPROXY_TO_PTHREAD=1
      -sJSPI=1
      -sPTHREAD_POOL_SIZE=${OPENBLACK_WEB_THREAD_POOL_SIZE}
      -sOFFSCREENCANVAS_SUPPORT=1
      -sMIN_WEBGL_VERSION=2
      -sMAX_WEBGL_VERSION=2
      -sFULL_ES3=1
      -sINITIAL_MEMORY=1024MB
      -sALLOW_MEMORY_GROWTH=1
      -sMAXIMUM_MEMORY=4GB
      -sSTACK_SIZE=8MB
      -sDEFAULT_PTHREAD_STACK_SIZE=2MB
      -sEXIT_RUNTIME=1
      -sENVIRONMENT=web,worker
      -sFETCH=1
      "--pre-js=${CMAKE_SOURCE_DIR}/web/page/canvas-keep.js"
      "--pre-js=${CMAKE_SOURCE_DIR}/web/page/pre.js"
      "--post-js=${CMAKE_SOURCE_DIR}/web/page/post.js"
      "--post-js=${CMAKE_SOURCE_DIR}/web/page/input.js"
    )
    if (OPENBLACK_WEB_DEBUG_INFO)
      # The link writes the whole debug information to the debug file and keeps only the build id and the name of the
      # file in the shipped WebAssembly. Emscripten then runs only the optimisations of the final WebAssembly that keep
      # the debug information valid.
      file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/web-debug")
      target_link_options(
        openblack PRIVATE -Wl,--build-id=sha1
        "-gseparate-dwarf=${OPENBLACK_WEB_DEBUG_FILE}"
      )
      # The -g option also makes the link keep the function names in the shipped WebAssembly. The debug file has them, so
      # a step after the link removes them from the shipped file. The code of the file does not move.
      find_program(
        OPENBLACK_LLVM_OBJCOPY llvm-objcopy
        HINTS "${EMSCRIPTEN_ROOT_PATH}/../bin" "$ENV{EMSDK}/upstream/bin"
        REQUIRED
      )
      add_custom_command(
        TARGET openblack
        POST_BUILD
        COMMAND "${OPENBLACK_LLVM_OBJCOPY}" --remove-section=name
                "$<TARGET_FILE_DIR:openblack>/openblack.wasm"
        COMMENT "Remove the function names from the shipped WebAssembly"
        VERBATIM
      )
    endif ()
    set_target_properties(openblack PROPERTIES SUFFIX ".js")
    set_property(
      TARGET openblack
      APPEND
      PROPERTY LINK_DEPENDS "${CMAKE_SOURCE_DIR}/web/page/canvas-keep.js"
               "${CMAKE_SOURCE_DIR}/web/page/pre.js"
               "${CMAKE_SOURCE_DIR}/web/page/post.js"
               "${CMAKE_SOURCE_DIR}/web/page/input.js"
    )
    # The page files go next to the game
    file(GLOB OPENBLACK_WEB_PAGE_FILES "${CMAKE_SOURCE_DIR}/web/page/*.css"
         "${CMAKE_SOURCE_DIR}/web/page/launcher*.js"
         "${CMAKE_SOURCE_DIR}/web/page/*-worker.js"
         "${CMAKE_SOURCE_DIR}/web/page/*-worklet.js"
         "${CMAKE_SOURCE_DIR}/web/page/asset-tiers.json"
    )
    # The page of a build with the error reports may connect to the origin of the DSN, which gets the reports. The
    # configure step writes the page with this origin in its content security policy. The page holds no key of the DSN.
    set(OPENBLACK_WEB_INDEX_SOURCE "${CMAKE_SOURCE_DIR}/web/page/index.html")
    set(OPENBLACK_WEB_INDEX "${CMAKE_CURRENT_BINARY_DIR}/web-page/index.html")
    set_property(
      DIRECTORY
      APPEND
      PROPERTY CMAKE_CONFIGURE_DEPENDS "${OPENBLACK_WEB_INDEX_SOURCE}"
    )
    file(READ "${OPENBLACK_WEB_INDEX_SOURCE}" OPENBLACK_WEB_INDEX_TEXT)
    if (OPENBLACK_SENTRY)
      openblack_sentry_report_origin(
        "${OPENBLACK_SENTRY_DSN}" OPENBLACK_SENTRY_REPORT_ORIGIN
      )
      if (OPENBLACK_SENTRY_REPORT_ORIGIN)
        string(REPLACE "connect-src 'self';"
                       "connect-src 'self' ${OPENBLACK_SENTRY_REPORT_ORIGIN};"
                       OPENBLACK_WEB_INDEX_TEXT "${OPENBLACK_WEB_INDEX_TEXT}"
        )
      endif ()
      list(APPEND OPENBLACK_WEB_PAGE_FILES "${OPENBLACK_SENTRY_BROWSER_SCRIPT}"
           "${OPENBLACK_SENTRY_BROWSER_LICENSE}"
      )
    endif ()
    file(CONFIGURE OUTPUT "${OPENBLACK_WEB_INDEX}" CONTENT
         "${OPENBLACK_WEB_INDEX_TEXT}" @ONLY
    )
    list(APPEND OPENBLACK_WEB_PAGE_FILES "${OPENBLACK_WEB_INDEX}")
    add_custom_command(
      TARGET openblack
      POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different ${OPENBLACK_WEB_PAGE_FILES}
              $<TARGET_FILE_DIR:openblack>
      COMMENT "Copy the web page of the game"
    )
    # The page takes its developer parameters (args and tool-file) only when the file developer-tools.txt is next to
    # it. The build without the developer tools removes the file.
    if (OPENBLACK_DEVELOPER_TOOLS)
      add_custom_command(
        TARGET openblack
        POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E touch
                $<TARGET_FILE_DIR:openblack>/developer-tools.txt
        COMMENT "Let the web page take its developer parameters"
      )
    else ()
      add_custom_command(
        TARGET openblack
        POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E rm -f
                $<TARGET_FILE_DIR:openblack>/developer-tools.txt
        COMMENT "Keep the developer parameters of the web page off"
      )
    endif ()
  elseif (APPLE)
    set(OPENBLACK_ICON_SOURCE_DIR ${CMAKE_SOURCE_DIR}/assets/resource/icon)
    set(OPENBLACK_ICON_BINARY_DIR ${CMAKE_BINARY_DIR}/assets/resource/icon)
    set(OPENBLACK_ICON_SOURCE
        ${OPENBLACK_ICON_SOURCE_DIR}/openblack-400x400.png
    )
    set(OPENBLACK_ICONSET_BINARY_DIR
        ${OPENBLACK_ICON_BINARY_DIR}/openblack.iconset
    )
    set(OPENBLACK_ICONSET_BINARY ${OPENBLACK_ICON_BINARY_DIR}/openblack.icns)
    add_custom_command(
      OUTPUT ${OPENBLACK_ICONSET_BINARY}
      COMMENT "Generate MacOSX bundle icon set"
      COMMAND ${CMAKE_COMMAND} -E make_directory ${OPENBLACK_ICONSET_BINARY_DIR}
      COMMAND sips -z 16 16 ${OPENBLACK_ICON_SOURCE_DIR}/openblack-256x256.png
              --out ${OPENBLACK_ICONSET_BINARY_DIR}/icon_16x16.png
      COMMAND sips -z 32 32 ${OPENBLACK_ICON_SOURCE_DIR}/openblack-256x256.png
              --out ${OPENBLACK_ICONSET_BINARY_DIR}/icon_32x32.png
      COMMAND
        ${CMAKE_COMMAND} -E copy
        ${OPENBLACK_ICON_SOURCE_DIR}/openblack-64x64.png
        ${OPENBLACK_ICONSET_BINARY_DIR}/icon_64x64.png
      COMMAND
        ${CMAKE_COMMAND} -E copy
        ${OPENBLACK_ICON_SOURCE_DIR}/openblack-128x128.png
        ${OPENBLACK_ICONSET_BINARY_DIR}/icon_128x128.png
      COMMAND
        ${CMAKE_COMMAND} -E copy
        ${OPENBLACK_ICON_SOURCE_DIR}/openblack-256x256.png
        ${OPENBLACK_ICONSET_BINARY_DIR}/icon_256x256.png
      COMMAND
        ${CMAKE_COMMAND} -E copy
        ${OPENBLACK_ICON_SOURCE_DIR}/openblack-400x400.png
        ${OPENBLACK_ICONSET_BINARY_DIR}/icon_400x400.png
      COMMAND iconutil -c icns ${OPENBLACK_ICONSET_BINARY_DIR} -o
              ${OPENBLACK_ICONSET_BINARY}
    )
    set_source_files_properties(
      ${OPENBLACK_ICONSET_BINARY} PROPERTIES MACOSX_PACKAGE_LOCATION
                                             "Resources"
    )
    target_sources(openblack PRIVATE ${OPENBLACK_ICONSET_BINARY})
    set_target_properties(
      openblack
      PROPERTIES MACOSX_BUNDLE_GUI_IDENTIFIER org.openblack.openblack
                 MACOSX_BUNDLE_ICON_FILE openblack.icns
                 MACOSX_BUNDLE_BUNDLE_VERSION ${openblack_VERSION}
                 MACOSX_BUNDLE_SHORT_VERSION_STRING ${openblack_VERSION}
    )
  endif ()

  # Installation configuration
  install(
    TARGETS openblack
    BUNDLE DESTINATION bundle
    RUNTIME DESTINATION bin
  )
  if (UNIX)
    install(
      FILES
        "${CMAKE_SOURCE_DIR}/assets/resource/shortcut/org.openblack.openblack.desktop"
      DESTINATION "share/applications"
    )
    foreach (RES 64 128 256)
      install(
        FILES
          "${CMAKE_SOURCE_DIR}/assets/resource/icon/openblack-${RES}x${RES}.png"
        DESTINATION "share/icons/hicolor/${RES}x${RES}/apps"
        RENAME "openblack.png"
      )
    endforeach ()
  endif ()

endif ()
