"""What the port needs different in the game's own C++ to run on a PC.

src/cxx stays as the original was, and what a mod changes is in that mod's own
patches.py (see mods/README.md). Each entry is (file, old text, new text, how often
the old text occurs); translate.py stops if a count is wrong, so an edit in
src/cxx cannot silently undo a change.

REPLACED are the functions that the port has instead. They are left out here, so that there is one of each in the
program: the linker stops if the port's is missing, or if one that is not in this list is there twice. Each entry is
(file, function as its definition names it, why); with None for the function the whole file is left out.
"""
import re

REPLACED = [
    ('movie.cc', None, 'spec/films.c: the original drives the console\'s drive and film decoder, and waits in loops of its own, '
                       'where SDL has to run here. The rest of the file is only for these three: PlayMovieFromCD, '
                       'PlayMovieFromBLBSectors, DisplayLoadingScreen'),
    ('cd.cc', 'CdSeekWithRetry', 'nothing calls it, and it starts a stream from the drive (CdRead2), which the port does not have'),
    ('menu.cc', 'OptionsMenu::OptionsMenu', 'extra/load_game.cc: with "Load game"'),
    ('hud.cc', 'PlayerState::LevelDone', 'extra/load_game.cc: the results screen saves the game'),
]
HEADERS = ['view.h', 'port_saves.h', 'port_hal.h', 'port_hooks.h']
PATCHES = [
    # main() in two parts, before its loop and once through it: the port has its own work between two steps
    # (port/spec/port_boot.c). The host does not make the static objects of the PlayStation's program.
    ('main.cc', 'int main() {\n', 'extern "C" void port_game_boot_init() {\n', 1),
    ('main.cc', '    PadInit(0);\n', '    port_boot_globals();\n    PadInit(0);\n', 1),
    ('main.cc', '    g_pPlayerState->Reset();\n', '    g_pPlayerState->Reset();\n    port_boot_level();\n', 1),
    ('main.cc', '    u8 skip = 0;\n', '', 1),
    ('main.cc', '    for (;;) {\n        TickCDStreamBuffer();\n        if (!skip) {\n',
     '}\nextern "C" void port_game_boot_frame() {\n    {\n        TickCDStreamBuffer();\n'
     '        if (g_portHooks.frame) g_portHooks.frame();\n        {\n', 1),
    ('main.cc', '        RunMode(g_pGameState);\n', '        RunMode(g_pGameState);\n        port_trace_step(g_pGameState);\n', 1),
    ('main.cc', '        skip = 0;\n', '', 1),
    # The debug menu has room for 30 levels and films, and the disc has 39. Only the levels are listed here.
    ('main.cc', '        g_DebugMenuItemNames[g_TotalMenuItems] = data->MovieId(i);\n', '', 1),
    # The layers tell the port how they repeat; see port_view_note_layer. Without it the renderer
    # leaves out the copies of those that do.
    ('world.cc', 'l->SetScrollX(def->scrollX);',
     'l->SetScrollX(def->scrollX); port_view_note_layer(l->grid, def->area.l, def->area.r, w, h, wrapX, wrapY,'
     ' def->scrollX, def->speedX, levelRight); port_view_note_rows(l->grid, def->area.t, def->area.b, wrapY,'
     ' def->scrollY, def->speedY, levelBottom);', 3),
    # The game is saved, so there may be no need for a password; see port_saves.h.
    ('menu.cc', '    if (!ending) g_pPlayerState->LevelDone();\n',
     '    if (!ending) g_pPlayerState->LevelDone();\n    if (!ending && port_saved_instead()) letterCount = 0;\n', 1),
    # The page with the saves is a stage that the disc does not have, and a results page without
    # a password has no tray for it: both are the disc's own sectors, changed after reading.
    ('world.cc', '{ return CdBLB_ReadSectors(sector, count, to); }',
     '{\n    if (!CdBLB_ReadSectors(port_load_page_sector(sector), count, to)) return 0;\n'
     '    port_load_page_edit(sector, (u8 *)to);\n    port_results_edit(sector, (u8 *)to);\n    return 1;\n}', 1),
    # And the port's own pictures, where the game looks for sprites that all levels have.
    ('world.cc', '    SetSpriteTables(0, &level);\n', '    port_load_page_header(header);\n    SetSpriteTables((u8 *)port_art_table(), &level);\n', 1),
    # When the memory is full: extra/full_heap.cc.
    ('screen.cc', '        at = heap->runs[at].next;\n    }\n    return 0;\n}',
     '        at = heap->runs[at].next;\n    }\n    return port_heap_full(size) ? AllocateFromHeap(heap, size * 16 - 4, 1, keep) : 0;\n}', 1),
    ('screen.cc', 'void Screen::InitRuns() {\n', 'void Screen::InitRuns() {\n    g_heapSpare = 0;\n', 1),
    # The build for finding mistakes (PORT_SANITIZE) tells ASan what of the heap is taken: see extra/heap_marks.cc.
    ('screen.hh', 'struct Screen {\n', 'extern "C" int g_heapSpare;\n#include "heap_marks.h"\nstruct Screen {\n', 1),
    ('gamestate.cc', '    ClearDefs();\n    PopSPUUploadBlock();\n    if (stage == 99) {',
     '    ClearDefs();\n    PopSPUUploadBlock();\n    port_heap_open(buffer, MEMORY_END - (u32)buffer);\n    if (stage == 99) {', 1),
    ('screen.cc', '    size *= count;\n    size = (size + 19) >> 4;\n', '    size *= count;\n    u32 asked = size;\n    size = (size + 19 + HEAP_GUARD) >> 4;\n', 1),
    ('screen.cc', '            if (!keep) *(u32 *)heap->runs[at].at = size;\n            u8 *p = heap->runs[at].at;\n',
     '            u8 *p = heap->runs[at].at;\n            port_heap_taken(p, asked + 4, size * 16);\n            if (!keep) *(u32 *)p = size;\n', 1),
    ('screen.cc', '    if (sized) blocks = (size + 19) >> 4;\n', '    if (sized) blocks = (size + 19 + HEAP_GUARD) >> 4;\n', 1),
    ('screen.cc', '    *(u32 *)at = 0;\n    u16 run = heap->firstRun;\n',
     '    port_heap_check(at, blocks * 16);\n    *(u32 *)at = 0;\n    port_heap_freed(at, blocks * 16);\n    u16 run = heap->firstRun;\n', 1),
    ('screen.cc', '        Fill((s32 *)runs[i].at, runs[i].units * 16, fill);\n',
     '        port_heap_open(runs[i].at, runs[i].units * 16);\n        Fill((s32 *)runs[i].at, runs[i].units * 16, fill);\n'
     '        port_heap_freed(runs[i].at, runs[i].units * 16);\n', 1),
    ('screen.cc', '    runs[99].next = 0xFFFF;\n}\n', '    runs[99].next = 0xFFFF;\n    port_heap_freed(start, bytes);\n}\n', 1),
    ('screen.hh', 'return unitsLeft >= 0xA00 &&', 'return unitsLeft - g_heapSpare >= 0xA00 &&', 1),
    ('world.cc', '        if ((turn & 1) && d->area.l < r.r', '        if ((turn & 1) && !port_heap_crowded() && d->area.l < r.r', 1),
    ('pickups.cc', '    if ((g_pGameState->frame & 7) == 0 && spriteId) {\n        Spark *s',
     '    if ((g_pGameState->frame & 7) == 0 && spriteId && !port_heap_crowded()) {\n        Spark *s', 1),
    ('objects.cc', '        g_pGameState->Add(new Shrapnel(0x8000, px, py, 0, 0));\n',
     '        if (!port_heap_crowded()) g_pGameState->Add(new Shrapnel(0x8000, px, py, 0, 0));\n', 1),
    # Found with the heap's marks. Something that is removed can take the thing with it whose turn is next (the hand of a clock
    # platform): that one was still called once, in memory that was free again.
    ('world.cc', 'void World::TickAll() {\n', 'static TickNode *whoIsNext;\nvoid World::TickAll() {\n', 1),
    ('world.cc', '        if (e->tick) (e->*e->tick)();\n        n = n->next;\n        ProcessRemoval();\n',
     '        if (e->tick) (e->*e->tick)();\n        whoIsNext = n->next;\n        ProcessRemoval();\n        n = whoIsNext;\n', 1),
    ('world.cc', '            if (!prev) ticking = l->next;\n',
     '            if (l == whoIsNext) whoIsNext = l->next;\n            if (!prev) ticking = l->next;\n', 1),
    ('world.cc', '        n->item->Flush();\n        n = n->next;\n        ProcessRemoval();\n',
     '        n->item->Flush();\n        whoIsNext = n->next;\n        ProcessRemoval();\n        n = whoIsNext;\n', 1),
    # A beam whose platform is gone goes too, after it has asked the deleted platform where it is. By then something else
    # can be in that memory. It is not drawn again, so its place does not matter.
    ('objects.cc', '    s16 tx, ty;\n    Update();\n    if (from) {\n',
     '    s16 tx, ty;\n    Update();\n    if (gone) {\n        g_pGameState->Send(EV_REMOVE, 0, this);\n        return;\n    }\n    if (from) {\n', 1),
    # Far to the right in a layer that goes twice as fast as the level, this does not fit into an int. What is used of it is the same.
    ('entity.cc', 'g_pWorld->camX * scrollX', '(u32)g_pWorld->camX * scrollX', 6),
    ('entity.cc', 'g_pWorld->camY * scrollY', '(u32)g_pWorld->camY * scrollY', 6),
    # A thing can name a path or a moving set of tiles that the level does not have. A path is then one that stays
    # where it is (two points, as the game divides by how many there are), and such a set is not made.
    ('level_data.cc', 'u16 LevelData::SwitchMapWidth(u16 n) {\n    n--;\n    if (switchMaps) return ((SwitchMap *)switchMaps->Get(n))->width;\n    return 0;',
     'static u32 noMap[8];\nstatic SwitchMap *MapOr(LevelData *d, u16 n) {\n    u16 m = n - 1;\n'
     '    if (m < d->SwitchMapCount()) return (SwitchMap *)d->switchMaps->Get(m);\n'
     '    SwitchMap *none = (SwitchMap *)noMap;\n    none->width = 2;\n    return none;\n}\n'
     'u16 LevelData::SwitchMapWidth(u16 n) {\n    return MapOr(this, n)->width;', 1),
    ('level_data.cc', '    n--;\n    if (switchMaps) return ((SwitchMap *)switchMaps->Get(n))->tiles;\n    return 0;',
     '    return MapOr(this, n)->tiles;', 1),
    ('level_data.cc', '    if (switchMaps) {\n        n--;\n        return ((SwitchMap *)switchMaps->Get(n))->at;',
     '    if (switchMaps) {\n        return MapOr(this, n)->at;', 1),
    ('gamestate.cc', '    Add(new TileSet(s, z, onPath, parallax));',
     '    if ((u16)(s->group - 1) < level.SwitchMapCount()) Add(new TileSet(s, z, onPath, parallax));', 1),
    # An effect of a sprite that the level does not have reads through an empty pointer as well.
    ('resident_seqs.cc', 'u16 FrameRef::Count() { return seq->count; }', 'u16 FrameRef::Count() { return seq ? seq->count : 0; }', 1),
    # Reads through an empty pointer, which do no harm on a PlayStation: a rope that has just left
    # the picture, and a sprite that the level does not have.
    ('effects.cc', '    Entity::Place();\n    s16 sx, sy;\n    if (def->backParallaxX', '    Entity::Place();\n    if (!def) return;\n    s16 sx, sy;\n    if (def->backParallaxX', 1),
    ('entity.cc', '    if (!pixels) return;\n    if (!drawAlways && IsOffScreen()) return;', '    if (!pixels || !sprite.frames) return;\n    if (!drawAlways && IsOffScreen()) return;', 1),
    # The same when its picture changes. One whose pictures are all in video memory has none then.
    ('entity.cc', 'void Entity::LoadFrame() {\n    Frame *f;\n', 'void Entity::LoadFrame() {\n    if (sharedPixels ? !frames.Count() : !sprite.frames) return;\n    Frame *f;\n', 1),
    # The PlayStation draws in two halves of its memory in turn, 256 lines apart, and these put the
    # origin back to theirs. Here there is one picture: all that is drawn after it was that much too
    # low in every second step.
    ('effects.cc', '        at.x = 0;\n        at.y = page << 8;\n', '        at.x = 0;\n        at.y = 0;\n', 1),
    ('drawable.cc', '        at.x = 0;\n        at.y = page << 8;\n', '        at.x = 0;\n        at.y = 0;\n', 1),
    # MidGrid finds one array of the stack behind another. A compiler of today puts them where it likes.
    ('drawable.cc', '(Sprt16 *)o[44];', 'tail[j];', 1),
    ('drawable.cc', 'o = (DrMode **)(j * 4 + (s32)head);', 'o = &head[j];', 1),
    # Where the two lists of packets begin. In the original neither this nor the program's data says, which
    # leaves them at address 0.
    ('screen.cc', '    w = 320;\n    h = 256;\n', '    static u32 lists[2];\n    frames[0].ot = &lists[0];\n    frames[1].ot = &lists[1];\n    w = 320;\n    h = 256;\n', 1),
    # ShapeList encodes negative offsets for the console. SetDrawOffset takes signed shorts here.
    ('drawable.cc', '        if (drawX < 0) at.x = drawX - 0x8000;\n'
                    '        else at.x = drawX;\n'
                    '        u32 down = buffer << 8;\n'
                    '        if ((s32)(drawY + down) < 0) { s32 to = down - 0x8000; at.y = drawY + to; }\n'
                    '        else at.y = drawY + down;\n',
     '        at.x = drawX;\n        at.y = drawY;\n', 1),
    # The layers: the same two changes. Whether one is in the picture goes by the wide and zoomed view, and
    # the renderer draws the copies of those that repeat (port_view_repeat).
    ('drawable.cc', 'void MidGrid::Draw() {\n'
                    '    if (!wrapX) {\n'
                    '        if (-drawX >> 4 >= area.l + area.r) return;\n'
                    '        if (-drawX + SCREEN->w - 1 >> 4 < area.l) return;\n'
                    '    }\n'
                    '    if (!wrapY) {\n'
                    '        if (-drawY >> 4 >= area.t + area.b) return;\n'
                    '        if (-drawY + SCREEN->h - 1 >> 4 < area.t) return;\n'
                    '    }\n'
                    '    u8 b = Buffer();\n    u16 xy[2];\n    xy[0] = 0;\n    s32 top = b << 8;\n    xy[1] = top;\n',
     'void MidGrid::Draw() {\n'
     '    if (port_view_layer_out(this, area.l, area.r, area.t, area.b, wrapX, wrapY)) return;\n'
     '    u8 b = Buffer();\n    u16 xy[2];\n    xy[0] = 0;\n    xy[1] = 0;\n', 1),
    ('drawable.cc', '    if (drawX < 0) xy[0] = drawX - 0x8000;\n    else xy[0] = drawX;\n    s32 base = b << 8;\n'
                    '    if (drawY + base < 0) xy[1] = drawY + (base - 0x8000);\n    else xy[1] = drawY + base;\n'
                    '    SetDrawOffset(&move[b], xy);\n    ::Queue(move[b]);\n}\n',
     '    xy[0] = drawX;\n    xy[1] = drawY;\n    SetDrawOffset(&move[b], xy);\n    ::Queue(move[b]);\n    port_view_repeat(this);\n}\n', 1),
    # With the wide view BigGrid's packets are made anew in each frame (port/decomp/layer/wide_layers.c).
    ('drawable.cc', 'void BigGrid::Queue() {\n', 'void BigGrid::Queue() {\n    if (port_view_wide_grid(this)) return;\n', 1),
    ('drawable.cc', '    xy[0] = 0;\n    xy[1] = b << 8;\n    SetDrawOffset(&reset[b], xy);\n',
     '    xy[0] = 0;\n    xy[1] = 0;\n    SetDrawOffset(&reset[b], xy);\n', 1),
    ('drawable.cc', '    if (drawX < 0) xy[0] = drawX - 0x8000;\n    else xy[0] = drawX;\n'
                    '    if (drawY + (b << 8) < 0) xy[1] = drawY + ((b << 8) - 0x8000);\n    else xy[1] = drawY + (b << 8);\n',
     '    xy[0] = drawX;\n    xy[1] = drawY;\n', 1),
    # A link has no length in its top byte here: it is a whole pointer. The packet has
    # to do nothing by itself then: what is in it is what was in that memory before.
    ('drawable.cc', '                setlen(d, 0);\n', '                d->code[0] = 0;\n', 1),
    # Beside the layer it looked into the map all the same. A map that is not on the disc has nothing there.
    ('drawable.cc', 'if (!*cell) skip = 1;', 'if (!skip && !*cell) skip = 1;', 1),
    # SmallGrid queues the rows or columns that are on the screen, and those that come round again a second
    # time. The wide view shows more of them, and the renderer makes the copies: all are queued here, once,
    # and the rest of the function is not reached.
    ('drawable.cc', 'void SmallGrid::Draw() {\n',
     'void SmallGrid::Draw() {\n    {\n'
     '        u8 b = Buffer();\n'
     '        u16 xy[2] = { 0, 0 };\n'
     '        SetDrawOffset(&reset[b], xy);\n'
     '        ::Queue(reset[b]);\n'
     '        s16 all = wrapW ? area.r : area.b;\n'
     '        Add(this, b, 0, all, 0, all);\n'
     '        xy[0] = drawX;\n'
     '        xy[1] = drawY;\n'
     '        SetDrawOffset(&move[b], xy);\n'
     '        ::Queue(move[b]);\n'
     '        port_view_repeat(this);\n'
     '        return;\n    }\n', 1),
    # The water (WarpedGrid) copies what is behind it from the picture. Here from the one picture there is, and from
    # all that is shown: counted from its top left corner, which a packet has no room for.
    ('effects.cc', '    s16 x = drawX;\n    s16 y = drawY;\n    s16 w = width;\n',
     '    s16 x = drawX + g_viewMargin;\n    s16 y = drawY + g_viewMarginY;\n    s16 w = width;\n', 1),
    ('effects.cc', 'if (left + w > SCREEN->w) w = SCREEN->w - x;',
     'if (left + w > SCREEN->w + 2 * g_viewMargin) w = SCREEN->w + 2 * g_viewMargin - x;', 1),
    ('effects.cc', 'if (y + h > SCREEN->h) h = SCREEN->h - y;',
     'if (y + h > SCREEN->h + 2 * g_viewMarginY) h = SCREEN->h + 2 * g_viewMarginY - y;', 1),
    ('effects.cc', '    s32 b = buffer;\n    if (b) fromY += 0x100;\n', '', 1),
    ('effects.cc', '    at[1] = b << 8;\n', '    at[1] = 0;\n', 1),
    ('effects.cc', '    clip.y = b << 8;\n', '    clip.y = 0;\n', 1),
    ('effects.cc', '        ADD(s);\n        s32 fy = fromY;\n', '        port_gpu_note_source(s, x, y);\n        ADD(s);\n        s32 fy = fromY;\n', 1),
    # Glenn Yntis standing idle: a result that nothing sets. On a PlayStation it is what register t0
    # holds, and all that send events call the handler through t0: its own address, so never 0. So
    # he takes no notice of anything but shots.
    ('bosses.cc', '    s32 result;\n    Point pos;\n    if (ev == EV_SHOT) {\n        pos.x = from->x;\n        pos.y = from->Y();\n        if (y - pos.y < 40) {\n            SetState((TickFn)&GlennYntis::ShotLow);',
     '    s32 result = 1;\n    Point pos;\n    if (ev == EV_SHOT) {\n        pos.x = from->x;\n        pos.y = from->Y();\n        if (y - pos.y < 40) {\n            SetState((TickFn)&GlennYntis::ShotLow);', 1),
    # PORT_DEMO, for tests: here, for the PlayStation starts a demo between the same two.
    ('gamestate.cc', '    g_pPlayerState->secrets = level.Secrets();\n    MakePlayer();\n',
     '    g_pPlayerState->secrets = level.Secrets();\n    port_demo_prestart(this);\n    MakePlayer();\n', 1),
    # Before the first step (0xFF) there is no kind to look at.
    ('level_data.cc', '    if (header->stepKind[step] == STEP_CREDITS) {\n', '    if (step < header->stepCount && header->stepKind[step] == STEP_CREDITS) {\n', 1),
    # A platform that follows a path, in a stage without any.
    ('clayball.cc', 'Point *path, s16 count, s16 ticks) {\n', 'Point *path, s16 count, s16 ticks) {\n    if (count <= 0) { out->x = 0; out->y = 0; return; }\n', 1),
    # The end of a function that has a result: what register v0 held there. Nothing uses it, but a
    # compiler of today may take it that this place is never reached.
    ('cd.cc', '            errors = 0;\n        }\n        return 0;\n    }\n}\n', '            errors = 0;\n        }\n        return 0;\n    }\n    return 1;\n}\n', 1),
    # What the old compiler let pass, and Clang does not: void * without a cast.
    ('gamestate.cc', 'UploadAudioToSPU(level->Sounds(), level->SoundPalette(),', 'UploadAudioToSPU((u32 *)level->Sounds(), (u16 *)level->SoundPalette(),', 1),
    ('level_data.cc', 'AssetList *list = primary;', 'AssetList *list = (AssetList *)primary;', 1),
    ('world.cc', 'u32 n = level.MovingTile(i) - 1;', 'u32 n = (u32)level.MovingTile(i) - 1;', 1),
    # The log says what of the disc's order is shown, also where nothing can be seen of it (a test, no disc image).
    ('gamestate.cc', 'static inline u8 ShowLoading(GameState *gs) {\n',
     'extern "C" void port_log(const char *fmt, ...);\nstatic inline u8 ShowLoading(GameState *gs) {\n', 1),
    ('gamestate.cc', '            mode = level.Advance();\n            switch (mode) {\n',
     '            mode = level.Advance();\n'
     '            if (mode && mode <= STEP_SCREEN2) port_log("order: %s %s", mode == STEP_MOVIE ? "film" : mode == STEP_CREDITS ? "credits"'
     ' : mode == STEP_LEVEL ? "level" : "picture", level.StepId());\n            switch (mode) {\n', 1),
    ('gamestate.cc', 'void GameState::ShowLoadingPicture() {\n', 'void GameState::ShowLoadingPicture() {\n    port_log("order: short loading picture");\n', 1),
]


def leave_out(name, text, replaced):
    """The text without the functions in the list. Before any change to it: one of a mod inside such a function
    would do nothing, and like this it no longer fits."""
    for file, function, _ in replaced:
        if file != name:
            continue
        if function is None:
            return re.sub(r'[^\n]', '', text)
        # Up to a closing bracket at the start of a line, or on the same line.
        text, n = re.subn(rf'^(?=\S)[^\n;{{}}]*(?<![\w:~]){re.escape(function)}\([^;{{}}]*\{{(?:[^\n]*\}}|.*?^\}})$',
                          lambda m: '\n' * m[0].count('\n'), text, flags=re.M | re.S)
        if n != 1:
            raise ValueError(f'port/cxx/patches.py: REPLACED: {n} definitions of {function} in {name} instead of one')
    return text


def apply(name, text, changes, where):
    for file, old, new, count in changes:
        if file != name:
            continue
        if text.count(old) != count:
            raise ValueError(f'{where}: expected {count} of {old!r} in {name}, found {text.count(old)}')
        text = text.replace(old, new)
    return text
