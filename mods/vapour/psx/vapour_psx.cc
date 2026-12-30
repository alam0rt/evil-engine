#include "vapour.h"

extern "C" int vapour_wanted() { return 1; }
extern "C" int vapour_fire_wanted() { return 0; }
extern "C" int vapour_lake_wanted() { return 0; }
extern "C" void vapour_lake(const VapourLake *, int, int, int, int, int, unsigned, void *, int) { }
extern "C" int vapour_also_wanted() { return 0; }
extern "C" int vapour_gusts_wanted() { return 0; }
extern "C" void vapour_lifts(const VapourWoods *, const VapourField *, const short *, int, int, int, unsigned, void *, int) { }
extern "C" void vapour_rain(int, const VapourWoods *, const VapourBody *, int, int, int, unsigned, void *, int) { }
extern "C" void vapour_no_flakes() { }
void vapour_pollen(int, int, int, int, unsigned, void *, int) {}
extern "C" unsigned *vapour_flakes_room(int) { return 0; }
extern "C" int vapour_has_flakes(int) { return 1; }
extern "C" void vapour_flakes(int, unsigned *, int, int) { }
extern "C" void vapour_snow(int, int, int, int, unsigned, void *, int) { }
extern "C" void vapour_follow(void *) { }
extern "C" void vapour_whole(int) { }
extern "C" void vapour_lid(const VapourLake *, int, int, unsigned, void *, int) { }
extern "C" void vapour_shroud(const VapourLake *, int, int, int, int, int, unsigned, void *, int) { }
extern "C" void vapour_falls(const VapourFalls *, int, int, int, int, unsigned, void *, int) { }
extern "C" void vapour_wisps(const VapourWisps *, int, int, unsigned, void *, int) { }
extern "C" void vapour_water(const VapourLake *, const VapourWater *, int, int, unsigned, void *, int) { }
extern "C" int vapour_fog_wanted(int) { return 0; }
extern "C" int vapour_lamps_wanted() { return 0; }
extern "C" int vapour_beams_wanted() { return 0; }
extern "C" void vapour_steams(int, int, const VapourField *, const short *, int, int, int, unsigned, void *, int) { }
extern "C" void vapour_stream(int, const VapourStream *, int, int, int, unsigned, void *, int) { }
extern "C" void vapour_stands(const unsigned char *, int) { }
extern "C" void vapour_murk(const VapourHalls *, void *, int, int, int, unsigned, void *, int) { }
extern "C" void vapour_halls_ready(const VapourHalls *) { }
extern "C" void vapour_hall(const VapourHalls *, int, int, void *, int, int, int, unsigned, void *, int) { }
extern "C" void vapour_moon(void *, int, int, int, void *, int) { }
extern "C" void vapour_shafts(int, int, int, int, int, unsigned, int) { }
extern "C" void vapour_beams(const VapourBeam *, void *, const VapourGlow *, int, int, void *, int) { }
extern "C" void vapour_fireflies(int, int, int, int, unsigned, void *, int) { }
extern "C" int vapour_garden_light() { return 64; }
extern "C" void vapour_tone(int, const unsigned char *, int, int, int, int, void *, int) { }
extern "C" int vapour_haze_wanted() { return 0; }
extern "C" int vapour_birds_wanted() { return 0; }
extern "C" void vapour_birds(int, const VapourBirds *, int, int, int, int, unsigned, void *, int) { }
extern "C" void vapour_lamps(const VapourLamp *, int, int, unsigned, int, int, void *, int) { }
extern "C" int vapour_test_counters() { return 0; }
extern "C" const VapourPlace *vapour_elsewhere(int, int) { return 0; }
extern "C" void vapour_front(const VapourField *, void *, int) { }
extern "C" void vapour_render(const VapourField *f, void *ot, int buffer) {
    if (f->r | f->g | f->b) vapour_grid(f, ot, buffer);
}
