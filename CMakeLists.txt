cmake_minimum_required(VERSION 3.18 FATAL_ERROR)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/CMakeModules")

# VCPKG has an imperfect android implementation.
# NDK must be in env and vcpkg_android.cmake selects architecture.
if (VCPKG_TARGET_ANDROID)
  set(ENV{ANDROID_NDK_HOME} ${ANDROID_NDK_HOME})
  include(vcpkg_android)
endif ()

# On Visual Studio generators default to using vcpkg as the most newbie friendly option
if (CMAKE_GENERATOR MATCHES "^Visual Studio")
  message(
    STATUS
      "Defaulting to using vcpkg in a Windows build environment. You can disable with OPENBLACK_USE_VCPKG"
  )
  option(OPENBLACK_USE_VCPKG
         "Resolve dependencies using the vcpkg submodule toolchain" ON
  )
else ()
  option(OPENBLACK_USE_VCPKG
         "Resolve dependencies using the vcpkg submodule toolchain" OFF
  )
endif ()

# If using vcpkg and not manually specified the toolchain then set it for them
if (OPENBLACK_USE_VCPKG AND NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  set(CMAKE_TOOLCHAIN_FILE
      ${CMAKE_CURRENT_SOURCE_DIR}/vcpkg/scripts/buildsystems/vcpkg.cmake
      CACHE STRING "Default to vcpkg toolchain file"
  )
endif ()

project(openblack VERSION 0.1.0)

# Ninja runs a job per core and more, and every link of the many executables reads the whole static library, so many
# links at once can run out of memory. Links, and compiles, go through pools of a few jobs each. Other generators
# ignore job pools.
set(OPENBLACK_LINK_JOBS
    2
    CACHE STRING "How many executables Ninja links at the same time"
)
if (NOT OPENBLACK_LINK_JOBS GREATER 0)
  set(OPENBLACK_LINK_JOBS 1)
endif ()
set_property(
  GLOBAL APPEND PROPERTY JOB_POOLS openblack_link_pool=${OPENBLACK_LINK_JOBS}
)
set(CMAKE_JOB_POOL_LINK openblack_link_pool)
set(OPENBLACK_COMPILE_JOBS
    8
    CACHE STRING "How many sources Ninja compiles at the same time"
)
if (NOT OPENBLACK_COMPILE_JOBS GREATER 0)
  set(OPENBLACK_COMPILE_JOBS 1)
endif ()
set_property(
  GLOBAL APPEND PROPERTY JOB_POOLS
                         openblack_compile_pool=${OPENBLACK_COMPILE_JOBS}
)
set(CMAKE_JOB_POOL_COMPILE openblack_compile_pool)

# The RelWithDebInfo build of MSVC inlines only the functions that are marked inline (/Ob1). The Release build that
# players get inlines all functions that suit (/Ob2), as the RelWithDebInfo builds of the other compilers do. The
# RelWithDebInfo build uses /Ob2 too, so that its profiles and frame times show the code that players run.
if (MSVC)
  foreach (language C CXX)
    string(REPLACE "/Ob1" "/Ob2" CMAKE_${language}_FLAGS_RELWITHDEBINFO
                   "${CMAKE_${language}_FLAGS_RELWITHDEBINFO}"
    )
  endforeach ()
endif ()

# Configure C++ standard
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Build everything of openblack with sanitizers, for example -DOPENBLACK_SANITIZE=address,undefined. Off by default.
# Use a Debug build in a separate build folder. MSVC supports only "address".
set(OPENBLACK_SANITIZE
    ""
    CACHE STRING "Sanitizers to build with (address, undefined; comma separated), empty for none"
)
if (OPENBLACK_SANITIZE)
  if (MSVC)
    if (NOT OPENBLACK_SANITIZE STREQUAL "address")
      message(FATAL_ERROR "OPENBLACK_SANITIZE supports only \"address\" with MSVC")
    endif ()
    add_compile_options(/fsanitize=address)
  else ()
    add_compile_options(-fsanitize=${OPENBLACK_SANITIZE} -fno-omit-frame-pointer)
    add_link_options(-fsanitize=${OPENBLACK_SANITIZE})
  endif ()
  message(STATUS "Sanitizers on: ${OPENBLACK_SANITIZE}")
endif ()

# don't allow in source builds
set(CMAKE_DISABLE_IN_SOURCE_BUILD ON)

# do find_package with CONFIG before MODULE
set(CMAKE_FIND_PACKAGE_PREFER_CONFIG ON)

# Output binaries to bin/
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/bin)

option(
  OPENBLACK_CLANG_TIDY_CHECKS
  "Do extra checks with clang-tidy if it's available (takes longer to build, enable for CI)"
  OFF
)
option(OPENBLACK_WARNINGS_AS_ERRORS
       "Treat warnings as errors (disable easier prototyping, enable for CI)"
       OFF
)
option(
  OPENBLACK_BINK_DECODER
  "Decode the game's Bink videos (without it they keep their timing and show black)"
  ON
)
# A small test program that builds the reader of a downloaded land (the ".map" file, the landscape, the land data and
# the paint of the block textures) with the address and undefined behaviour sanitizers, for clang or gcc only
option(
  OPENBLACK_PARSER_SANITIZERS
  "Build openblack_parser_sanitizer_tests: the land reader under ASan and UBSan (clang or gcc)"
  OFF
)
option(OPENBLACK_TRACE_TIME
       "Compilation Time analysis (only available with clang)" OFF
)
# The debug inspector: a server on 127.0.0.1 that agents and tools query the game's state and control its run through,
# started with --inspect-port. For debug and development builds; zero cost when off.
if (EMSCRIPTEN
    OR ANDROID
    OR CMAKE_BUILD_TYPE STREQUAL "Release"
)
  set(OPENBLACK_INSPECTOR_DEFAULT OFF)
else ()
  set(OPENBLACK_INSPECTOR_DEFAULT ON)
endif ()
option(OPENBLACK_INSPECTOR
       "Build the debug inspector into the game (debug and development builds)"
       ${OPENBLACK_INSPECTOR_DEFAULT}
)
# The developer tools: the debug windows and the editor, the inspector, the testbed scenarios, the debug keys, and the
# options of the command line and the web page that only developers and tools use. The builds that players get (the
# *-shipping presets) set it off. Then the program does not have these tools, and it ignores their options.
option(
  OPENBLACK_DEVELOPER_TOOLS
  "Build the developer tools into the game (off for the builds that players get)"
  ON
)
if (OPENBLACK_DEVELOPER_TOOLS)
  add_compile_definitions(OPENBLACK_DEVELOPER_TOOLS)
elseif (OPENBLACK_INSPECTOR)
  message(STATUS "OPENBLACK_DEVELOPER_TOOLS is off: the build has no inspector")
  set(OPENBLACK_INSPECTOR
      OFF
      CACHE
        BOOL
        "Build the debug inspector into the game (debug and development builds)"
        FORCE
  )
endif ()
# The error and crash reports to Sentry. The desktop game and the game server use sentry-native with the crashpad
# backend. The web game uses the Sentry browser SDK in its page (CMakeModules/SentryBrowser.cmake). The game sends
# reports only when the player turns on the option. The game server sends reports when it has a DSN.
# OPENBLACK_SENTRY_DSN gives a DSN to the build. Keep it in the cache of the build only, and never in a file of the
# repository. On the desktop, the SENTRY_DSN environment variable comes first.
if (ANDROID OR IOS)
  set(OPENBLACK_SENTRY_DEFAULT OFF)
else ()
  set(OPENBLACK_SENTRY_DEFAULT ON)
endif ()
# The web build writes the DWARF debug information of the game code (names and source lines) to a file of its own, so
# that Sentry can show the source lines of the stacks of the web reports. The page never loads the file. The shipped
# WebAssembly keeps only its build id and the name of the file. Emscripten then runs fewer optimisations of the final
# WebAssembly (see the note at OPENBLACK_WEB_DEBUG_FILE in src/CMakeLists.txt).
option(OPENBLACK_WEB_DEBUG_INFO
       "Web build: write the DWARF debug information to a separate file" OFF
)
option(OPENBLACK_SENTRY "Send error and crash reports to Sentry"
       ${OPENBLACK_SENTRY_DEFAULT}
)
set(OPENBLACK_SENTRY_DSN
    ""
    CACHE STRING
          "The Sentry DSN of the build. Keep it out of the repository."
)
# The web build uses the 128-bit vector instructions of WebAssembly, which all current desktop browsers have. The
# compiler uses them only where the results stay the same.
if (EMSCRIPTEN)
  add_compile_options(-msimd128)
  # The count of the workers that the page makes at the start, one for each thread that the game can run at one time.
  # The link gives it to PTHREAD_POOL_SIZE (src/CMakeLists.txt). The code checks it against the threads of the game
  # (src/Common/WebThreadBudget.h).
  set(OPENBLACK_WEB_THREAD_POOL_SIZE 40)
  add_compile_definitions(OPENBLACK_WEB_THREAD_POOL_SIZE=${OPENBLACK_WEB_THREAD_POOL_SIZE})
endif ()

find_program(
  CLANG_TIDY NAMES clang-tidy-7 clang-tidy-6.0 clang-tidy-5.0 clang-tidy-4.0
                   clang-tidy
)

find_package(SDL2 CONFIG REQUIRED)

find_package(Stb QUIET)
if (NOT Stb_FOUND)
  find_path(
    Stb_INCLUDE_DIR
    NAMES stb_image_write.h stb_image.h stb_rect_pack.h
    PATHS /usr/include/stb REQUIRED
  )
endif ()

find_package(unofficial-minizip CONFIG QUIET)
if (TARGET unofficial::minizip::minizip)
  add_library(minizip::minizip ALIAS unofficial::minizip::minizip)
else ()
  find_package(PkgConfig)
  pkg_check_modules(minizip REQUIRED minizip IMPORTED_TARGET)
  add_library(minizip::minizip ALIAS PkgConfig::minizip)
  target_link_libraries(PkgConfig::minizip INTERFACE z ${minizip_LIBRARIES})
endif ()

# patch until next glm release
find_package(glm REQUIRED)
if (TARGET glm AND NOT TARGET glm::glm)
  add_library(glm::glm ALIAS glm)
endif ()

# The world's maths must give the same bits on every build: the desktop, the web and the server's. glm adds the parts of a
# four-part dot product in another order with MSVC than with other compilers, so openblack takes glm with a patch that
# keeps one order (vcpkg-overlay-ports/glm). A glm without the patch, as a system's own, stops the configure.
function (openblack_check_glm_dot_order)
  get_target_property(dirs glm::glm INTERFACE_INCLUDE_DIRECTORIES)
  foreach (dir ${dirs})
    if (EXISTS "${dir}/glm/detail/func_geometric.inl")
      file(READ "${dir}/glm/detail/func_geometric.inl" text)
      string(FIND "${text}" "openblack: the same order of the additions" at)
      if (at EQUAL -1)
        message(
          FATAL_ERROR
            "${dir}/glm has no patch for the order of its dot product: use vcpkg with vcpkg-overlay-ports/glm"
        )
      endif ()
      return()
    endif ()
  endforeach ()
endfunction ()
openblack_check_glm_dot_order()

# vcpkg loses the dependency of bx on windows which fails to pull in all headers
find_package(bgfx REQUIRED)
if (TARGET bgfx::bgfx AND TARGET bgfx::bx)
  target_link_libraries(bgfx::bgfx INTERFACE bgfx::bx)
endif ()

find_path(
  DRLIBS_INCLUDE_DIRS REQUIRED
  NAMES dr_flac.h dr_mp3.h dr_wav.h
  PATHS /usr/include/dr_libs
)

find_package(OpenAL REQUIRED)
find_package(imgui REQUIRED)
find_package(spdlog 1.3.0 REQUIRED)
find_package(EnTT 3.7.0 CONFIG REQUIRED) # only available as a config
find_path(CXXOPTS_INCLUDE_DIRS "cxxopts.hpp")
if (OPENBLACK_SENTRY AND EMSCRIPTEN)
  include(SentryBrowser)
elseif (OPENBLACK_SENTRY)
  find_package(sentry CONFIG REQUIRED)
  # The crashpad backend starts crashpad_handler, which must be next to the program. vcpkg keeps it with the tools of
  # the port.
  find_program(
    OPENBLACK_CRASHPAD_HANDLER crashpad_handler
    PATHS "${sentry_DIR}/../../tools/sentry-native"
    NO_DEFAULT_PATH
  )
  if (NOT OPENBLACK_CRASHPAD_HANDLER)
    message(FATAL_ERROR "OPENBLACK_SENTRY: no crashpad_handler next to ${sentry_DIR}")
  endif ()
  # On Windows, the module of Windows Error Reporting for crashpad goes next to the handler too. No library loads it,
  # so the copy of the vcpkg libraries does not find it.
  if (WIN32)
    find_file(
      OPENBLACK_CRASHPAD_WER crashpad_wer.dll
      PATHS "${sentry_DIR}/../../bin"
      NO_DEFAULT_PATH
    )
  endif ()
endif ()
# Copies crashpad_handler next to the program of the target, after each build, when the build has the reports
function (openblack_copy_crashpad_handler target)
  if (OPENBLACK_SENTRY AND NOT EMSCRIPTEN)
    add_custom_command(
      TARGET ${target}
      POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different
              "${OPENBLACK_CRASHPAD_HANDLER}" $<TARGET_FILE_DIR:${target}>
      COMMENT "Copy crashpad_handler next to ${target}"
    )
    if (OPENBLACK_CRASHPAD_WER)
      add_custom_command(
        TARGET ${target}
        POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${OPENBLACK_CRASHPAD_WER}" $<TARGET_FILE_DIR:${target}>
        COMMENT "Copy crashpad_wer.dll next to ${target}"
      )
    endif ()
  endif ()
endfunction ()

include(ClangFormat)

# gets bundled dependencies (imgui, bgfx.cmake)
add_subdirectory(externals)
add_subdirectory(components/l3d)
add_subdirectory(components/cam)
add_subdirectory(components/edt)
add_subdirectory(components/exc)
add_subdirectory(components/pack)
add_subdirectory(components/lnd)
add_subdirectory(components/landgen)
add_subdirectory(components/anm)
add_subdirectory(components/glw)
add_subdirectory(components/morph)
add_subdirectory(components/helpdude)
add_subdirectory(components/creaturemind)
add_subdirectory(components/gamesave)
add_subdirectory(components/psys)
add_subdirectory(components/physconst)
add_subdirectory(components/sas)
add_subdirectory(components/bink)
add_subdirectory(components/dance)
add_subdirectory(components/hnd)
add_subdirectory(components/gestures)
add_subdirectory(components/rawimage)
add_subdirectory(components/ScriptLibrary)
add_subdirectory(components/lhvmlang)
add_subdirectory(components/lhvmdecompiler)
add_subdirectory(components/lhvmcompiler)
add_subdirectory(components/inspector)
add_subdirectory(components/helpstats)
add_subdirectory(components/creaturehtml)
add_subdirectory(components/lhp)
add_subdirectory(components/lobbyapi)
add_subdirectory(components/onlinemap)
add_subdirectory(components/computersettings)
add_subdirectory(components/creatureuploadcfg)
add_subdirectory(src)
add_subdirectory(apps/camtool)
add_subdirectory(apps/l3dtool)
add_subdirectory(apps/packtool)
add_subdirectory(apps/lndtool)
add_subdirectory(apps/anmtool)
add_subdirectory(apps/glwtool)
add_subdirectory(apps/morphtool)
add_subdirectory(apps/datatool)
add_subdirectory(apps/binktool)
add_subdirectory(apps/creaturemindtool)
add_subdirectory(apps/creaturemindcheck)
add_subdirectory(apps/lhvmtool)
# The creature upload tool is for the desktop. It shows the dialog of the game's tool on Windows only.
if (NOT ANDROID AND NOT EMSCRIPTEN)
  add_subdirectory(apps/creatureupload)
endif ()
# The dedicated server runs on a computer of its own, not on a phone or in a web page
if (NOT ANDROID AND NOT EMSCRIPTEN)
  add_subdirectory(apps/openblack-server)
endif ()

# The file readers and the tools give values to the game's logic. Thus each of their float operations must also round
# one time, as in the game's library. When a compiler fuses a multiply and an add (clang and GCC on ARM64), the results
# are different from the results of a computer that does not fuse them. These options go only to the targets in the
# components and apps folders.
function (openblack_round_each_float_operation folder)
  get_property(
    targets
    DIRECTORY ${folder}
    PROPERTY BUILDSYSTEM_TARGETS
  )
  foreach (target ${targets})
    get_target_property(type ${target} TYPE)
    if (type
        MATCHES
        "^(STATIC_LIBRARY|SHARED_LIBRARY|MODULE_LIBRARY|OBJECT_LIBRARY|EXECUTABLE)$"
    )
      target_compile_options(
        ${target}
        PRIVATE "$<IF:$<CXX_COMPILER_ID:MSVC>,/fp:precise,-ffp-contract=off>"
      )
    endif ()
  endforeach ()
  get_property(
    folders
    DIRECTORY ${folder}
    PROPERTY SUBDIRECTORIES
  )
  foreach (child ${folders})
    openblack_round_each_float_operation(${child})
  endforeach ()
endfunction ()
get_property(
  openblack_folders
  DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
  PROPERTY SUBDIRECTORIES
)
foreach (folder ${openblack_folders})
  file(RELATIVE_PATH relative_folder ${CMAKE_CURRENT_SOURCE_DIR} ${folder})
  if (relative_folder MATCHES "^(components|apps)/")
    openblack_round_each_float_operation(${folder})
  endif ()
endforeach ()

# Map CMAKE_HOST_SYSTEM_PROCESSOR value
if (${CMAKE_HOST_SYSTEM_PROCESSOR} STREQUAL "AMD64"
    OR ${CMAKE_HOST_SYSTEM_PROCESSOR} STREQUAL "x86_64"
)
  set(OPENBLACK_HOST_ARCH "x64")
elseif (${CMAKE_HOST_SYSTEM_PROCESSOR} STREQUAL "x86"
        OR ${CMAKE_HOST_SYSTEM_PROCESSOR} STREQUAL "i386"
)
  set(OPENBLACK_HOST_ARCH "Win32")
elseif (${CMAKE_HOST_SYSTEM_PROCESSOR} STREQUAL "ARM64")
  set(OPENBLACK_HOST_ARCH "ARM64")
else ()
  set(OPENBLACK_HOST_ARCH ${CMAKE_HOST_SYSTEM_PROCESSOR})
endif ()

# Cross compile check
if (CMAKE_CROSSCOMPILING)
  set(OPENBLACK_CROSSCOMPILING ON)
endif ()
if (MSVC)
  if (NOT "${OPENBLACK_HOST_ARCH}" STREQUAL "${CMAKE_VS_PLATFORM_NAME}"
      AND VCPKG_TARGET_TRIPLET
      AND NOT VCPKG_TARGET_TRIPLET MATCHES "${OPENBLACK_HOST_ARCH}*"
  )
    set(OPENBLACK_CROSSCOMPILING ON)
  endif ()
endif ()

if (NOT OPENBLACK_CROSSCOMPILING) # Requires python and running compiled apps
  add_subdirectory(test/mock)
endif ()

find_package(GTest CONFIG)
if (GTest_FOUND AND NOT OPENBLACK_CROSSCOMPILING)
  enable_testing()
  add_subdirectory(test)
endif ()

# Set openblack project as default startup project in Visual Studio
set_property(
  DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT openblack
)
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

# The game's logic must give the same floating point results on every build, as the game's own did with one rounding
# for each operation. Fused or reassociated float math changes them, so these flags stop the configure.
function (openblack_check_deterministic_fp)
  set(flags
      "${CMAKE_CXX_FLAGS} ${CMAKE_CXX_FLAGS_RELEASE} ${CMAKE_CXX_FLAGS_RELWITHDEBINFO} ${CMAKE_CXX_FLAGS_DEBUG}"
  )
  foreach (target openblack_lib openblack_systems openblack)
    if (TARGET ${target})
      get_target_property(options ${target} COMPILE_OPTIONS)
      if (options)
        string(APPEND flags " ${options}")
      endif ()
    endif ()
  endforeach ()
  foreach (
    bad
    "/fp:fast"
    "/fp:contract"
    "/arch:AVX2"
    "/arch:AVX512"
    "-ffast-math"
    "-mfma"
    "-ffp-contract=fast"
    "-ffp-contract=on"
    "-ffp-model=fast"
    "-ffp-model=aggressive"
    "-fassociative-math"
    "-funsafe-math-optimizations"
    "-Ofast"
    "-mrelaxed-simd"
    "-march=native"
  )
    string(FIND "${flags}" "${bad}" at)
    if (NOT at EQUAL -1)
      message(
        FATAL_ERROR
          "${bad}: fused or reassociated float math changes the game's results. Remove it."
      )
    endif ()
  endforeach ()
endfunction ()
openblack_check_deterministic_fp()
