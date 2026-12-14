file(GLOB SOURCES "${CMAKE_CURRENT_LIST_DIR}/src/*.cpp")
file(GLOB HEADERS "${CMAKE_CURRENT_LIST_DIR}/include/landgen/*.h")

add_library(landgen STATIC ${SOURCES} ${HEADERS})

target_include_directories(
  landgen PUBLIC $<INSTALL_INTERFACE:include>
                 $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_link_libraries(landgen PUBLIC lnd)

if (OPENBLACK_CLANG_TIDY_CHECKS)
  if (CLANG_TIDY)
    set_target_properties(landgen PROPERTIES CXX_CLANG_TIDY ${CLANG_TIDY})
  else ()
    message("Clang-tidy checks requested but unavailable")
  endif ()
endif ()

# The same seed and settings must give the same land on every platform. The generator uses only additions,
# multiplications, divisions, square roots and rounding to whole numbers, which IEEE 754 makes the same everywhere. The compiler must not fuse a
# multiplication and an addition into one instruction, because a fused result rounds differently. MSVC does not fuse
# them with /fp:precise.
if (MSVC)
  target_compile_definitions(landgen PRIVATE _HAS_EXCEPTIONS=0)
  target_compile_options(landgen PRIVATE /W4 /WX /EHs-c- /fp:precise)
else ()
  target_compile_options(
    landgen PRIVATE -Wall -Wextra -pedantic -Werror -fno-exceptions
                    -ffp-contract=off
  )
endif ()

# The maths functions of the C library (sine, tangent, exponent, power, hypotenuse and the others) give different last
# bits on Windows, on each Linux C library and on the web. The generator uses its own sine and cosine (Turn.h) and
# square roots, so the configure stops when a source calls one of the library functions.
foreach (source ${SOURCES} ${HEADERS})
  file(
    STRINGS ${source} calls
    REGEX
      "std::(sin|cos|tan|asin|acos|atan|atan2|sinh|cosh|tanh|exp|exp2|expm1|log|log2|log10|log1p|pow|cbrt|hypot|erf|erfc|tgamma|lgamma|fmod|remainder)\\("
  )
  if (calls)
    message(
      FATAL_ERROR
        "${source}: the land generator must not call the maths functions of the C library: ${calls}"
    )
  endif ()
endforeach ()

set_property(TARGET landgen PROPERTY FOLDER "components")

# The tool that prints the hashes of generated lands, to compare the lands of two platforms
add_executable(landgen_hash ${CMAKE_CURRENT_LIST_DIR}/tools/LandHashTool.cpp)
target_link_libraries(landgen_hash PRIVATE landgen)
if (MSVC)
  target_compile_options(landgen_hash PRIVATE /fp:precise)
else ()
  target_compile_options(landgen_hash PRIVATE -ffp-contract=off)
endif ()
set_property(TARGET landgen_hash PROPERTY FOLDER "components")
