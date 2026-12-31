"""Share the console panel without replacing the disc's title or pause logic."""
HEADERS = ['title_psx.h']
PATCHES = [
    ('menu.cc', 'void OptionsMenu::Tick() {', '''void OptionsMenu::Tick() {
    if (title_panel(pad->pressed, pad->held)) { idleFrames = 0; return; }''', 1),
    ('gamestate.cc', '    if (pauseTimer) {', '''    if (paused && !pauseTimer && title_panel(pad->pressed, pad->held)) {
        /* Consume menu input but keep ticking the paused HUD and frame counter. */
    } else if (pauseTimer) {''', 1),
    ('main.cc', '        g_pGameState->Render();', '''        title_draw();
        g_pGameState->Render();''', 1),
]
