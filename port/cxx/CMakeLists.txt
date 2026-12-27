# The matched C++ in src/cxx, built for the host. See README.md here.
#
# translate.py rewrites each file for the PSX object layout; the sources are
# not edited. The few functions that the port has instead are left out: REPLACED
# in patches.py. Any other that is there twice, or missing, is the linker's error.
set(CXX_SRC_DIR ${REPO_ROOT}/src/cxx)
set(CXX_OUT_DIR ${CMAKE_CURRENT_BINARY_DIR}/translated)

file(GLOB CXX_SOURCES CONFIGURE_DEPENDS ${CXX_SRC_DIR}/*.cc)
file(GLOB CXX_HEADERS CONFIGURE_DEPENDS ${CXX_SRC_DIR}/*.hh)
set(CXX_TRANSLATED)
foreach(source ${CXX_SOURCES})
    get_filename_component(name ${source} NAME)
    list(APPEND CXX_TRANSLATED ${CXX_OUT_DIR}/${name})
endforeach()

add_custom_command(
    OUTPUT ${CXX_TRANSLATED}
    COMMAND ${PYTHON3} ${CMAKE_CURRENT_SOURCE_DIR}/translate.py ${BITS_OPTION} --mods=${MOD_LIST} ${CXX_SRC_DIR} ${CXX_OUT_DIR}
    DEPENDS ${CXX_SOURCES} ${CXX_HEADERS} ${CMAKE_CURRENT_SOURCE_DIR}/translate.py ${CMAKE_CURRENT_SOURCE_DIR}/pointers64.py
            ${CMAKE_CURRENT_SOURCE_DIR}/patches.py ${MOD_PATCHES} ${MOD_DIR}/mods.py ${PROJECT_BINARY_DIR}/mods.txt
            ${REPO_ROOT}/tools/cxx_symbols.py ${REPO_ROOT}/tools/cxx_symbols.txt
            ${REPO_ROOT}/symbol_addrs.txt
    COMMENT "Translating src/cxx for the host")

include(game_options.cmake)

add_subdirectory(extra)

add_library(game_cxx OBJECT ${CXX_TRANSLATED})
target_include_directories(game_cxx BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(game_cxx PROPERTIES CXX_STANDARD 14 CXX_EXTENSIONS ON)
target_compile_options(game_cxx PRIVATE ${GAME_CXX_OPTIONS})
