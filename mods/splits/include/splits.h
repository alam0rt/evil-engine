/* =============================================================================
 * splits.h  --  what a program that watches the game can read in its memory
 * =============================================================================
 * It is found by its mark, 16 bytes, which are there once in the memory that can be
 * written. All numbers are 32 bits, little end first, in builds of 32 and 64 bits.
 * This form never changes: new things are added at the end, and `size` grows.
 * ========================================================================== */
#ifndef SPLITS_H
#define SPLITS_H

enum { SPLITS_MENU, SPLITS_PLAYING, SPLITS_BETWEEN, SPLITS_FINISHED };

typedef struct SplitsBlock {
    char     mark[16];          /* "SKULLMONKEYS-RUN"                                      */
    unsigned size;              /* of all this, in bytes                                   */
    unsigned state;             /* SPLITS_...; BETWEEN = loading, films, results: no time passes */
    unsigned kind;              /* 1 Klassic, 2 ReSkullpted, 3 custom, 0 else              */
    unsigned games;             /* goes up by one with each New Game, not custom ones: start the timer */
    unsigned level, stage;      /* the present one, or the last                            */
    unsigned stageSteps;        /* since it began, deaths included; 50 are a second        */
    unsigned gameSteps;         /* since New Game, or since a saved game was loaded        */
    unsigned stagesDone;        /* finished ones in this game: split                       */
    unsigned deaths;            /* in this game                                            */
    unsigned loaded;            /* 1 = it goes on from a saved game, so the time is not all of it */
} SplitsBlock;

extern SplitsBlock g_splits;

#endif
