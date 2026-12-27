# For the C++ of the game, and what is written like it (extra/, the mods).
include(CheckCXXCompilerFlag)
set(GAME_CXX_OPTIONS
    -w                                  # it is as it was; nothing in it is to be made nicer
    -fno-threadsafe-statics
    -fno-delete-null-pointer-checks)    # `if (!this)` can be true: Klaymen's bird is sent away without being there
# Keep stores to an object made before its constructor or at the end of its destructor, such as the
# final vtable pointer. A Clang that does not know the option does not leave them out either.
check_cxx_compiler_flag(-fno-lifetime-dse HAVE_LIFETIME_DSE)
if(HAVE_LIFETIME_DSE)
    list(APPEND GAME_CXX_OPTIONS -fno-lifetime-dse)
endif()
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    list(APPEND GAME_CXX_OPTIONS
        -fpermissive                    # gcc 2.7.2 idioms
        -fno-toplevel-reorder)          # the symbol aliases must reach the assembler before the code
                                        # that uses them; Clang always puts them first
endif()
if(BITS EQUAL 64)
    # A pointer that is put into a number, or made of one, by hand: pointers64.py has to know of it.
    list(REMOVE_ITEM GAME_CXX_OPTIONS -w -fpermissive)
    list(APPEND GAME_CXX_OPTIONS -Wno-write-strings -Werror=int-to-pointer-cast)
endif()
