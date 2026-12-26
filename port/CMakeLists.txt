# The PC build: the game's own code (src/cxx), what replaces the PlayStation (port) and the mods.
# It is a 32-bit program: the game keeps pointers in 4 bytes, and its data are laid out for that.
#
#     make                 from the folder above; see README.md
cmake_minimum_required(VERSION 3.20)
project(skullmonkeys_port C)

# Use the same multilib driver (port-cc wraps gcc) for C++. The game needs a C++
# frontend, not a separate 32-bit C++ runtime.
set(CMAKE_CXX_COMPILER "${CMAKE_C_COMPILER}" CACHE FILEPATH "32-bit C++ compiler")
enable_language(CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED OFF)   # decomp C is not strict C11
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(REPO_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/..)

# --- 32-bit ABI: load-bearing, not a preference (see plan §2) ----------------
add_compile_options(-m32)
add_link_options(-m32)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(PYTHON3 ${Python3_EXECUTABLE})

# --- the version, which recordings carry too -----------------------------------
set(PORT_VERSION "" CACHE STRING "empty: what git describe says")
set(version "${PORT_VERSION}")
if(NOT version)
    execute_process(COMMAND git describe --tags --always --dirty WORKING_DIRECTORY ${REPO_ROOT}
        OUTPUT_VARIABLE version OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
endif()
if(NOT version)
    set(version "unknown")
endif()
file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/version/port_version.h CONTENT "#define PORT_VERSION \"${version}\"\n" @ONLY)
include_directories(${CMAKE_CURRENT_BINARY_DIR}/version)
message(STATUS "Version: ${version}")

# --- mods (see ../mods/README.md) ---------------------------------------------
set(MODS "all" CACHE STRING "all, none, or the names of mods with commas between")
set(MOD_DIR ${REPO_ROOT}/mods)
execute_process(COMMAND ${PYTHON3} ${MOD_DIR}/mods.py order pc "${MODS}"
    OUTPUT_VARIABLE MOD_NAMES OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
string(REPLACE "\n" ";" MOD_NAMES "${MOD_NAMES}")
file(GLOB MOD_TOMLS CONFIGURE_DEPENDS ${MOD_DIR}/*/mod.toml)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${MOD_TOMLS} ${MOD_DIR}/mods.py)
set(MOD_SRC)            # C for the host
set(MOD_GAME_SRC)       # C++ like the game's, translated with it
set(MOD_PATCHES)
foreach(mod ${MOD_NAMES})
    file(GLOB pc CONFIGURE_DEPENDS ${MOD_DIR}/${mod}/pc/*.c)
    file(GLOB game CONFIGURE_DEPENDS ${MOD_DIR}/${mod}/game/*.cc)
    file(GLOB changes CONFIGURE_DEPENDS ${MOD_DIR}/${mod}/patches.py)
    list(APPEND MOD_SRC ${pc})
    list(APPEND MOD_GAME_SRC ${game})
    list(APPEND MOD_PATCHES ${changes})
endforeach()
list(JOIN MOD_NAMES "," MOD_LIST)
if(MOD_NAMES)
    execute_process(COMMAND ${PYTHON3} ${MOD_DIR}/mods.py table pc "${MODS}"
        OUTPUT_VARIABLE table COMMAND_ERROR_IS_FATAL ANY)
    file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/evil_mods.c CONTENT "${table}" @ONLY)
    list(APPEND MOD_SRC ${CMAKE_CURRENT_BINARY_DIR}/evil_mods.c)
endif()
# Changes when another set of mods is chosen, so that the game is translated again.
file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/mods.txt CONTENT "${MOD_LIST}\n" @ONLY)
message(STATUS "Mods: ${MOD_LIST}")

# --- the TARGET_PC pivot: injected into EVERY translation unit ---------------
# Order matters: port_config.h must be seen before common.h so its INCLUDE_ASM /
# PSX_REG neutralisation and the 32-bit assert take effect. port/include comes
# first on the include path so LIB*.H resolve to the PC shims, not psyq/.
add_compile_definitions(TARGET_PC=1 _LANGUAGE_C)
include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}/include   # port shims (LIB*.H -> psyq_pc.h) FIRST
    ${REPO_ROOT}/include                  # shared game headers (common.h, Game/)
)
foreach(mod ${MOD_NAMES})
    include_directories(${MOD_DIR}/${mod}/include)
endforeach()
add_compile_options(-include ${CMAKE_CURRENT_SOURCE_DIR}/include/port_config.h)

# --- tolerate the decomp's pre-C99-strict idioms on a modern GCC -------------
# GCC 14+ promotes these to hard errors; the byte-match C relies on the lax
# behaviour. None of these affect codegen correctness for the port.
add_compile_options(
    -fno-strict-aliasing
    -fno-builtin              # game supplies its own mem*/str* in some paths
    $<$<COMPILE_LANGUAGE:C>:-fcommon> # tentative defs merge (decomp targets gcc 2.7.2;
                              # modern gcc defaults to -fno-common, which turns
                              # the engine's multi-TU `T x asm("D_..")` gp-rel
                              # tentative globals into duplicate strong defs)
    $<$<COMPILE_LANGUAGE:C>:-Wno-incompatible-pointer-types>
    $<$<COMPILE_LANGUAGE:C>:-Wno-int-conversion>
    $<$<COMPILE_LANGUAGE:C>:-Wno-implicit-function-declaration>
    $<$<COMPILE_LANG_AND_ID:C,GNU>:-Wno-builtin-declaration-mismatch>
    $<$<COMPILE_LANGUAGE:C>:-Wno-implicit-int>
    $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>   # no C++ runtime is linked
    $<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>
)

# --- to find mistakes: make check-sanitize -------------------------------------
set(PORT_SANITIZE "" CACHE STRING "for gcc's -fsanitize, such as address,undefined")
if(PORT_SANITIZE)
    # Going on after a finding shows the others too; tools/check_sanitize.py fails for any.
    add_compile_options(-O1 -fsanitize=${PORT_SANITIZE} -fsanitize-recover=all -fno-omit-frame-pointer)
    # Negative numbers shifted left: how the game makes its fixed point numbers, everywhere. gcc
    # defines the result, the same as on a PlayStation. Shifts that are too far are still found.
    add_compile_options(-fno-sanitize=shift-base)
    add_link_options(-fsanitize=${PORT_SANITIZE})
    add_compile_definitions(PORT_SANITIZED=1)      # they describe crashes themselves
endif()

# --- sources -----------------------------------------------------------------
file(GLOB SPEC_SRC       CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/spec/*.c)
# decomp/ holds the generated weak stub/global TUs at the top level AND the
# hand/m2c functional-C bodies for still-asm GAME functions under per-segment
# subdirs (decomp/<seg>/<Func>.c). Recurse so both are compiled; a strong body
# there overrides the weak stub in _autostubs.c automatically.
file(GLOB_RECURSE DECOMP_SRC CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/decomp/*.c)

# NOTE: src/libs/*.c (the decompiled PSY-Q libraries: libcd, libspu, libvoice)
# are DELIBERATELY EXCLUDED. They are matched MIPS-faithful C that dereferences
# PSX kernel/hardware globals (BIOS_CALLBACK_TABLES, SPU_REGISTER_BASE, ...)
# which don't exist on PC. Per docs/plans/pc-port.md §3, the HAL layer REPLACES
# them: the full PSY-Q surface (Cd*, Spu*, Pad*, VSync*, *Callback, ...) is
# provided by port/spec/{cd_files,spu_sdl,pad_sdl,gte,gpu_gl,bios}.c instead.

add_subdirectory(cxx)

# The generated weak stubs and globals go in a library so they come last: the
# first weak definition wins, and the matched C++ (also weak) must beat a stub.
set(FALLBACK_SRC
    ${CMAKE_CURRENT_SOURCE_DIR}/decomp/_autostubs.c
    ${CMAKE_CURRENT_SOURCE_DIR}/decomp/_autoglobals.c)
list(REMOVE_ITEM DECOMP_SRC ${FALLBACK_SRC})
add_library(port_fallback STATIC ${FALLBACK_SRC})

add_executable(skullmonkeys
    $<TARGET_OBJECTS:game_cxx>
    $<TARGET_OBJECTS:game_cxx_extra>
    cxx/support.cc
    ${SPEC_SRC}
    ${DECOMP_SRC}
    ${MOD_SRC}
)

target_link_libraries(skullmonkeys PRIVATE port_fallback)
target_link_options(skullmonkeys PRIVATE -Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/exports.map)
set_target_properties(skullmonkeys PROPERTIES LINK_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/exports.map)

# An import hashes a whole disc, which takes far too long at -O0.
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/spec/sha256.c PROPERTIES COMPILE_OPTIONS "-O2")

# --- optional SDL2 -----------------------------------------------------------
# host_main.c compiles with or without SDL (falls back to a windowless boot that
# still exercises the link + HAL abort path). When SDL2 is present we link it
# and flag the SDL path on. A 32-bit package is required (pkgsi686Linux.*).
# OpenGL is not linked: SDL finds it when the program starts (port_gl.h).
#
# The 32-bit SDL2 lives at a pkg-config prefix the flake exports as
# PORT_PKG_CONFIG_PATH (see flake.nix shellHook). Point pkg-config there so we
# resolve the i686 build rather than any 64-bit SDL2 on the default path.
find_package(PkgConfig QUIET)
set(SDL2_FOUND FALSE)
if(PkgConfig_FOUND)
    if(DEFINED ENV{PORT_PKG_CONFIG_PATH})
        set(ENV{PKG_CONFIG_PATH} "$ENV{PORT_PKG_CONFIG_PATH}")
    endif()
    pkg_check_modules(SDL2 QUIET sdl2)
endif()
# For a release: SDL inside the program (tools/build_sdl.sh), and an error instead of a build without it.
option(PORT_STATIC_SDL "link SDL into the program" OFF)
if(PORT_STATIC_SDL)
    if(NOT SDL2_FOUND)
        message(FATAL_ERROR "PORT_STATIC_SDL: no SDL2 in PORT_PKG_CONFIG_PATH")
    endif()
    set(SDL2_LIBRARIES ${SDL2_STATIC_LIBRARIES})
    set(SDL2_LIBRARY_DIRS ${SDL2_STATIC_LIBRARY_DIRS})
    target_link_options(skullmonkeys PRIVATE -static-libgcc)
endif()

if(SDL2_FOUND)
    target_compile_definitions(skullmonkeys PRIVATE PORT_HAVE_SDL2=1)
    target_include_directories(skullmonkeys PRIVATE ${SDL2_INCLUDE_DIRS})
    target_link_directories(skullmonkeys PRIVATE ${SDL2_LIBRARY_DIRS})
    target_link_libraries(skullmonkeys PRIVATE ${SDL2_LIBRARIES})
    message(STATUS "SDL2 found (pkg-config): real window enabled")
else()
    message(STATUS "SDL2 not found: building windowless (link + HAL-abort probe only)")
endif()

# A number for exactly this program: a crash in the log file names it, and tools/crash_names.py compares it.
target_link_options(skullmonkeys PRIVATE -Wl,--build-id=sha1)

# math + dl are cheap and often needed by the decomp/libc glue.
target_link_libraries(skullmonkeys PRIVATE m)

message(STATUS "Port sources: ${CMAKE_CURRENT_SOURCE_DIR} (32-bit, TARGET_PC)")
