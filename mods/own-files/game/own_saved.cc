/* The sprites that are kept in video memory (resident_seqs.cc): new pictures are put there at once. */
#include "game.hh"
#include "screen.hh"
#include "resident_seqs.hh"
#include "own_files.h"

extern "C" void own_saved_shared(unsigned id) {
    static u8 buffer[256 * 256];
    ResidentSeq *s = residentSeqs->Find(id);
    if (!id || !s) return;
    SpriteRef r(id);
    if (!r.found || r.count != s->count) return;
    LoadClut(r.palette, s->clut.x, s->clut.y);
    for (s16 i = 0; i < s->count; i++) {
        ResidentFrame *f = &s->frames[i];
        Frame *from = r.frames + i;
        s32 wide = (from->box.r + 3) & 0xFFFC, high = from->box.b;
        if (!f->owned || wide <= 0 || high <= 0 || wide * high > (s32)sizeof(buffer)) continue;
        for (s32 n = 0; n < wide * high; n++) buffer[n] = 0;
        r.Draw(i, buffer, wide, 0, 0);
        VramRect to;
        to.x = f->vram.x;
        to.y = f->vram.y;
        to.w = wide >> 1;
        to.h = high;
        LoadImage(&to, buffer);
    }
    DrawSync(0);
}
