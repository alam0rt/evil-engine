#include "game.hh"
#include "screen.hh"
#include "title_psx.h"
#include "psx_mods.hh"

int titlePanelOpen;
extern "C" int title_panel(unsigned pressed, unsigned held) {
    /* Select alone is part of several pause codes. */
    if (!titlePanelOpen) {
        if (!(held & PADselect) || !(pressed & PADLup)) return 0;
        titlePanelOpen = 1;
    } else if (pressed & (PADselect | PADRup | PADstart)) titlePanelOpen = 0;
#ifdef PSX_VAPOUR
    else if (pressed & PADRdown) vapourOff = !vapourOff;
#endif
    return 1;
}

static void bar(TilePrim *p, int y, int h, int r, int g, int b) {
    setlen(p, 3);
    p->code = 0x60;
    p->r0 = r; p->g0 = g; p->b0 = b;
    p->x0 = 36; p->y0 = y; p->w = 248; p->h = h;
    AddPrim(SCREEN->frame->ot, p);
}

/* The game opens its font at (16,32). AddPrim prepends, so the panel goes
 * into the ordering table before the world, the font on top at flush. */
extern "C" void title_draw() {
    static TilePrim back[2][3];
    if (!titlePanelOpen) return;
    TilePrim *p = back[SCREEN->buffer];
    FntPrint("\n\n\n     EVIL ENGINE    /    MODS\n\n");
    int i;
    for (i = 0; psxMods[i]; ++i) {
        FntPrint("     %s", psxMods[i]);
#ifdef PSX_VAPOUR
        if (i == PSX_VAPOUR) FntPrint(vapourOff ? "               OFF" : "               ON");
#endif
        FntPrint("\n");
    }
#ifdef PSX_VAPOUR
    FntPrint("\n     X       TOGGLE VAPOUR\n");
    bar(p + 2, 72 + 8 * PSX_VAPOUR, 8, 104, 53, 35);
    i += 2;
#endif
    FntPrint("\n     SELECT  BACK");
    bar(p + 1, 46, 3, 239, 155, 62);
    bar(p, 46, 50 + 8 * i, 23, 18, 31);
}
