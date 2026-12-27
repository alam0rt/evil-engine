"""Where a place with vapour starts, what moves in it, and where it is drawn, see include/vapour.h."""
HEADERS = ['vapour.h']
PATCHES = [
    ('world.cc', 'void World::MakeLayers() {\n', 'void World::MakeLayers() {\n    vapour_stage(level.Level(), level.Stage());\n', 1),
    ('world.cc', '            AddLayer(l);', '            AddLayer(l);\n            vapour_layer(i, l->grid, def->scrollX == 0x10000 && def->scrollY == 0x10000);', 3),
    ('world.cc', 'SCREEN->SetBackground(back[0], back[1], back[2]);',
     'SCREEN->SetBackground(lake_back(level.Level(), back[0]), lake_back(level.Level(), back[1]), lake_back(level.Level(), back[2]));', 1),
    ('world.cc', 'SetScrollX(def->scrollX)', 'SetScrollX(lake_side(i, def->scrollX))', 3),
    ('world.cc', 'SetScrollY(def->scrollY)', 'SetScrollY(lake_sink(i, def->scrollY))', 3),
    ('world.cc', 'Layer(&def->tint,', 'Layer((Color *)lake_tint(i, &def->tint),', 3),
    ('world.cc', 'void World::PlaceEntities() {',
     'void World::PlaceEntities() {\n    vapour_begin(this);', 1),
    ('entity.cc', '    if (sharedPixels) {',
     '    if (vapour_collect && ctx->visible) vapour_sprite(this);\n    if (sharedPixels) {', 1),
    ('world.cc', 'void World::Render() {',
     'void World::Render() {\n    int vapour = vapour_depth(this);', 1),
    # Keep the original grids up to date, including their tile packet caches.
    # Only unlink those that this place hides from this picture.
    ('world.cc', 'l->item->Draw();', '''{
        if (vapour && l->item->z <= vapour) { vapour_draw(); vapour = 0; }
        vapour_lit(this, l->item);
        vapour_before(l->item);
        lake_draw(l->item);
        if (vapour_hides(l->item)) {
            u32 *ot = SCREEN->frame->ot;
            u32 head = *ot;
            l->item->Draw();
            *ot = head;
        } else l->item->Draw();
    }''', 1),
    ('world.cc', '}\n/* Something asks to be taken out:', '    if (vapour) vapour_draw();      /* nothing was behind it */\n    vapour_lit(this, 0);\n}\n/* Something asks to be taken out:', 1),
]
