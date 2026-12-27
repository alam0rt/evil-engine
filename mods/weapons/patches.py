"""One button for the chosen special weapon, see include/weapons.h. All of these do nothing when it is off."""
HEADERS = ['weapons.h']
PATCHES = [
    ('player.cc', '    if (input) (this->*(input))();\n    Update();', '    weapons_tick(this);\n    if (input) (this->*(input))();\n    Update();', 1),
    ('player.cc', 'u8 Player::UsePowerup() {\n    u8 none = 0;\n', 'u8 Player::UsePowerup() {\n    u8 none = 0;\n    u16 pressed = weapons_pressed(this, pInput->pressed);\n', 1),
    ('player.cc', '    if (pInput->pressed & PADL1) {\n', '    if (pressed & PADL1) {\n', 1),
    ('player.cc', 'if (pInput->pressed & PADL2) {\n', 'if (pressed & PADL2) {\n', 1),
    ('player.cc', 'if (pInput->pressed & PADR1) {\n', 'if (pressed & PADR1) {\n', 1),
    ('player.cc', 'if (pInput->pressed & PADR2) {\n', 'if (pressed & PADR2) {\n', 1),
    ('player.cc', 'if (PressedShoulder(this)) Play(', 'if (!weapons_air(this) && PressedShoulder(this)) Play(', 3),
    ('main.cc', 'u32 pads = PadRead(1);', 'u32 pads = weapons_pad(PadRead(1));', 1),
    ('hud.cc', 'void Hud::Tick() { Refresh(); }', 'void Hud::Tick() { Refresh(); weapons_hud(this); }', 1),
    ('hud.cc', '    if (ev == EV_COUNTER) {\n', '    if (ev == EV_COUNTER) {\n        if (weapons_counter(this, arg)) return 0;\n', 1),
    ('hud.cc', 'void Hud::PauseOn() {\n', 'void Hud::PauseOn() {\n    weapons_hud_home(this);\n', 1),
    ('pickups.cc', '    x = WorldX() - g_pGameState->CameraX();\n    y = WorldY() - g_pGameState->CameraY();\n    SetXform(&Placed::FixedX);\n    SetYform(&Placed::FixedY);\n    from.x = x;',
     '    weapons_fly(&to.x, &to.y, tx, ty);\n    x = WorldX() - g_pGameState->CameraX();\n    y = WorldY() - g_pGameState->CameraY();\n    SetXform(&Placed::FixedX);\n    SetYform(&Placed::FixedY);\n    from.x = x;', 1),
]
