"""Collect visible sprite motion during placement. Queue the mist behind the platforms."""
HEADERS = ['vapour.h']
PATCHES = [
    ('world.cc', '            AddLayer(l);', '            AddLayer(l);\n            if (i < 2) vapour_clouds[i] = l->grid;', 3),
    ('world.cc', 'void World::PlaceEntities() {',
     'void World::PlaceEntities() {\n    vapour_begin(this);', 1),
    ('entity.cc', '    if (sharedPixels) {',
     '    if (vapour_collect && ctx->visible) vapour_sprite(this);\n    if (sharedPixels) {', 1),
    ('world.cc', 'void World::Render() {',
     'void World::Render() {\n    int mist = vapour_depth(this), hideClouds = mist;', 1),
    # Keep the original grids up to date, including their tile packet caches.
    # Only unlink the two cloud strips from this picture.
    ('world.cc', 'l->item->Draw();', '''{
        if (mist && l->item->z <= mist) { vapour_draw(); mist = 0; }
        if (hideClouds && (l->item == vapour_clouds[0] || l->item == vapour_clouds[1])) {
            u32 *ot = SCREEN->frame->ot;
            u32 head = *ot;
            l->item->Draw();
            *ot = head;
        } else l->item->Draw();
    }''', 1),
]
