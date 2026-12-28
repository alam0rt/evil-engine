"""No Ma Bird, and where a death leads. Does nothing when it is off."""
HEADERS = ['evil_mode.h']
PATCHES = [
    ('gamestate.cc', 'void GameState::MakeCheckpointFlag(SpawnDef *s) {\n',
     'void GameState::MakeCheckpointFlag(SpawnDef *s) {\n    if (evil_mode_on() && !demo) return;\n', 1),
    # Before title-menu's way for a custom game. A bonus room ends with a fall and goes on where he was, as always. Finn's
    # stage is one too.
    ('gamestate.cc', '        if (levelOver) {\n            if (evil_play_kind()',
     '        if (levelOver) {\n            if (evil_mode_on() && !demo && !bonusLevel && evil_mode_death()) {\n            } else if (evil_play_kind()', 1),
]
