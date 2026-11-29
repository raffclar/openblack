set(CREATUREMINDCHECK creaturemindcheck.cpp)

source_group(apps\\creaturemindcheck FILES ${CREATUREMINDCHECK})

add_executable(creaturemindcheck ${CREATUREMINDCHECK})

target_link_libraries(creaturemindcheck PRIVATE creaturemind)

if (OPENBLACK_CLANG_TIDY_CHECKS)
  if (CLANG_TIDY)
    set_target_properties(
      creaturemindcheck PROPERTIES CXX_CLANG_TIDY ${CLANG_TIDY}
    )
  else ()
    message("Clang-tidy checks requested but unavailable")
  endif ()
endif ()

if (MSVC)
  target_compile_definitions(creaturemindcheck PRIVATE _HAS_EXCEPTIONS=0)
  target_compile_options(creaturemindcheck PRIVATE /W4 /WX /EHs- /EHc-)
else ()
  target_compile_options(
    creaturemindcheck PRIVATE -Wall -Wextra -pedantic -Werror -fno-exceptions
  )
endif ()

# The online service runs the program in its own container, which has an other C library. A static program needs no
# library of the container, and it loads no library after it starts.
if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_link_options(creaturemindcheck PRIVATE -static)
endif ()

set_property(TARGET creaturemindcheck PROPERTY FOLDER "tools")
