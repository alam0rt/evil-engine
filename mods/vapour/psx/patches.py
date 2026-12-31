"""Keep the two cloud strips scrolling even when the grid replaces them."""
HEADERS = ['vapour.h']
PATCHES = [
    ('world.cc', 'void World::MakeLayers() {', '''void World::MakeLayers() {
    vapour_stage(level.Level(), level.Stage());''', 1),
    ('world.cc', '            AddLayer(l);', '''            AddLayer(l);
            if (i < 2) vapour_layer(i, l->grid, 0);''', 3),
    ('world.cc', 'void World::Render() {', '''void World::Render() {
    int depth = vapour_depth(this);
    int clouds = depth == 800;''', 1),
    ('world.cc', 'l->item->Draw();', '''{
        if (depth && l->item->z <= depth) { vapour_draw(); depth = 0; }
        if (clouds && vapour_hides(l->item)) {
            u32 *ot = SCREEN->frame->ot;
            u32 head = *ot;
            l->item->Draw();
            *ot = head;
        } else l->item->Draw();
    }
    if (depth) vapour_draw();''', 1),
]
