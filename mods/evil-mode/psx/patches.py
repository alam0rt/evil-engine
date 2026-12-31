"""Use the original level transition. Bonus falls and recorded demos keep their own rules."""
PATCHES = [
    ('gamestate.cc', 'void GameState::MakeCheckpointFlag(SpawnDef *s) {\n',
     'void GameState::MakeCheckpointFlag(SpawnDef *s) {\n    if (!demo) return;\n', 1),
    ('gamestate.cc', '            } else if (!g_pPlayerState->lives) {', '''            } else if (!demo) {
                g_pPlayerState->Reset();
                if (level.Level() == 2 && level.Stage() == 1) {
                    /* Already here, with no checkpoint. Avoid reading the level from CD again. */
                    g_pPlayerState->level = 2;
                    g_pPlayerState->secrets = level.Secrets();
                    ++g_pPlayerState->lives;  /* Respawn spends one */
                    resumed = resumeMode = resumeSmall = 0;
                    Respawn();
                } else if (level.Level() == 2) {
                    nextLevel = 1;
                } else {
                    level.SeekLevel(2, 0, 0);
                    nextLevel = 99;
                }
            } else if (!g_pPlayerState->lives) {''', 1),
]
