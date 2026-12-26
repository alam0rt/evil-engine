#include "vapour.h"

extern "C" int vapour_wanted() { return 1; }
extern "C" const VapourPlace *vapour_elsewhere() { return 0; }
extern "C" void vapour_render(const VapourField *f, void *ot, int buffer) {
    vapour_grid(f, ot, buffer);
}
