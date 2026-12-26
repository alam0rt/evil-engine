# The solver goes over thousands of cells in each step, so it is always built to be quick, also in a
# build to try things out; and with SSE2, which 32-bit compilers leave out by themselves: every PC has it,
# and it does four cells at once.
set_source_files_properties(${CMAKE_CURRENT_LIST_DIR}/pc/flow.c PROPERTIES COMPILE_OPTIONS
    "-O3;-fbuiltin;-fno-math-errno;-fno-trapping-math;-msse2;-mfpmath=sse")
