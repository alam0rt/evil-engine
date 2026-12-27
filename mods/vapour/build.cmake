# These go over thousands of cells and grains in each step, so they are always built to be quick, also in a
# build to try things out. SSE2, which the whole port has, does four cells at once.
set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/pc/flow.c ${CMAKE_CURRENT_LIST_DIR}/pc/mist.c
    ${CMAKE_CURRENT_LIST_DIR}/pc/ground.c ${CMAKE_CURRENT_LIST_DIR}/pc/grains.c
    ${CMAKE_CURRENT_LIST_DIR}/pc/woods.c ${CMAKE_CURRENT_LIST_DIR}/pc/flakes.c ${CMAKE_CURRENT_LIST_DIR}/pc/air.c PROPERTIES COMPILE_OPTIONS
    "-O3;-fbuiltin;-fno-math-errno;-fno-trapping-math")
