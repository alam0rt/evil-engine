/* weapons_pc.c  --  the setting, the keys and the wheel. */
#include <SDL2/SDL.h>

#include "evil.h"
#include "port_runtime.h"
#include "title.h"
#include "view.h"
#include "weapons.h"

static int s_weapons = 1;

int weapons_wanted(void) {
    static EvilForced forced = { "PORT_WEAPONS", 0, 0 };
    return evil_wanted(&forced, 1, s_weapons);
}

/* A replay has all of this in its buttons already. */
static int key(int sym) {
    if (!weapons_playing() || evil_watching()) return 0;
    switch (sym) {
    case SDLK_f: weapons_key(WEAPONS_USE); return 1;
    case SDLK_1:
    case SDLK_2:
    case SDLK_3:
    case SDLK_4: weapons_key(WEAPONS_FIRST + (sym - SDLK_1)); return 1;
    }
    return 0;
}
static int wheel(int by) {
    if (!weapons_playing() || evil_watching()) return 0;
    for (; by > 0; by--) weapons_key(WEAPONS_BACK);
    for (; by < 0; by++) weapons_key(WEAPONS_ON);
    return 1;
}

/* The key that uses it, over the chosen one while all four are shown. */
static void draw(void) {
    TitlePage p;
    int x, y, viewX, viewY, viewW, viewH;
    char name[24] = "F";
    double unit, size, left, line;
    if (evil_watching() || !weapons_shown(&x, &y) || !port_gpu_view(&viewX, &viewY, &viewW, &viewH)) return;
    if (port_pad_has_controller()) port_pad_button_name(weapons_use_button(), name, sizeof(name));
    if (!port_title_over_begin(&p)) return;
    unit = (double)viewW / (VIEW_W + 2 * g_viewMargin);
    size = 0.85 * unit;
    left = viewX + x * unit - port_title_page_width(name) * size / 2;
    line = viewY + (y - 22 + 2 * g_viewMarginY) * unit;
    port_title_page_ink(left + unit, line + unit, size, name, 0, 0.8f);
    port_title_page_ink(left, line, size, name, 0xFFE9B0, 1);
    port_title_page_end();
}

static const PortSetting k_settings[] = {
    { "choose_weapon", &s_weapons, 0, 1, "choose a special weapon with L1 and R1 (Q and E, the wheel, 1 to 4) and use it with Triangle (F); 0 = a button for each, as in the original",
      SETTING_GAME, "CHOOSE WEAPON", "L1 AND R1 CHOOSE A SPECIAL WEAPON, AND ONE BUTTON USES IT. OFF: A BUTTON FOR EACH", .locked = evil_locked, .play = EVIL_PART },
};
static void event(const EvilEvent *e) {
    if (e->what == EVIL_STAGE_START) weapons_forget();
    if (e->what == EVIL_HURT) weapons_hurt();
}

const EvilMod evil_weapons = { .name = "weapons", .settings = k_settings, .settingCount = 1, .key = key, .wheel = wheel, .draw_over = draw, .event = event };
