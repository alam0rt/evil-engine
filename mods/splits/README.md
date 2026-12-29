# Splits

For speedruns: programs that measure a run are told what happens in the game.

## LiveSplit

1. In LiveSplit: right click, Control, Start TCP Server. Compare against Game Time.
2. In the game: Options → Game → LIVESPLIT, EACH STAGE or EACH LEVEL (`livesplit = 1` or `2` in the settings).

New Game then resets and starts the timer, and each finished stage, or each finished level, is a split. The game
time is that of the game's own steps, 50 a second: loading, films and the pages with results take none. The 1970's rooms are
no level of their own. A saved game and a custom game start nothing.

It speaks only with LiveSplit on the same computer (port 16834), and only with the setting on. If nobody answers, the
game says so once and goes on.

## For other timers: a block in memory

It is always there and costs nothing. `include/splits.h` describes it: 16 bytes `SKULLMONKEYS-RUN` to search for in the memory
that can be written, then numbers of 32 bits. Its form stays as it is; new numbers are added at the end.

- start: `games` goes up
- split: `stagesDone` goes up
- time: `gameSteps` / 50 seconds; it stands still while `state` is not 1

`tools/check_splits.py --watch PID` reads it from outside and may serve as an example. `tools/check_splits.py PORT` checks
both ways: it plays LiveSplit, finishes some stages, and compares.
