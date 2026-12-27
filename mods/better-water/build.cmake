# It goes over thousands of places in each step, so it is always built to be quick, see ../vapour/build.cmake.
set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/pc/water_sim.c PROPERTIES COMPILE_OPTIONS
    "-O3;-fbuiltin;-fno-math-errno;-fno-trapping-math")
