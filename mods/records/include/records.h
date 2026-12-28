/* records.h  --  what was done in each stage, and the best of it. */
#ifndef MOD_RECORDS_H
#define MOD_RECORDS_H

/* The order is that of the file; add new ones at the end of the list. */
#define RECORDS_COUNTS(X) \
    X(steps)     /* 50 a second, without pauses */ \
    X(deaths) X(jumps) X(bounces) X(hurts) X(clayballs) X(enemies) X(shots) X(secrets) \
    X(distance)  /* in pixels */ \
    X(specials)  /* the other weapons that were used */

typedef struct Counts {
#define X(name) unsigned name;
    RECORDS_COUNTS(X)
#undef X
} Counts;

enum { RECORDS_LEVELS = 32, RECORDS_STAGES = 16 };
/* What a finished stage can be marked with. */
enum {
    RECORDS_NO_SHOTS = 1,               /* no weapon was used, where there is somebody to use it on */
    RECORDS_EVERY_ENEMY = 2,            /* each of the stage was beaten, at least once: evil_enemies */
    RECORDS_UNDER_PAR = 4
};
typedef struct StageRecord {
    unsigned started, finished;
    Counts all;                         /* every visit together */
    unsigned chain;                     /* the most bounces in a row */
    unsigned official;                  /* finished with everything as in the original */
} StageRecord;

/* The best of the same kind of game and under the same rules (EvilMod.rule): with a double
 * jump, say, a stage takes less. "klassic", "reskullpted" or "custom", and the rules after it. */
typedef struct BestRecord {
    int level, stage;
    char rules[96];
    unsigned finished;
    Counts quickest;                    /* the whole of that visit */
    unsigned leastDeaths;               /* maybe of another one    */
    unsigned marks;                     /* RECORDS_..., each maybe of another one */
} BestRecord;

/* A game from its start to where it is now. It goes on with the saved game of that order,
 * also with what was played after saving and then lost. */
typedef struct GameRecord {
    unsigned order;                     /* of the saved game; 0 = not saved yet */
    char rules[96];
    unsigned whole;                     /* from the first level on      */
    unsigned mixed, code;               /* the rules changed; a cheat code was used */
    unsigned score;                     /* when finished                */
    unsigned char full[RECORDS_LEVELS]; /* a bit for each stage that was finished with all of its Swirly Qs and 1970s icons */
    Counts all;
} GameRecord;

const StageRecord *records_of(int level, int stage);    /* 0 = there is no such stage */
const BestRecord *records_best(int level, int stage, const char *rules);     /* or 0 */
const Counts *records_now(void);                        /* of the present visit       */

/* In how many parts of the game a Swirly Q or a 1970s icon was left: 0 = a 100% game. Every finished one is also Any%. */
int records_left(const GameRecord *g);
unsigned records_to_beat(int level, int stage);          /* that of a filmed speedrun, in steps; 0 = it has none */
unsigned records_par(int level, int stage);              /* in steps; 0 = it has none: bosses, own maps */
void records_time(char *out, unsigned size, unsigned steps);      /* 1:02.34 */
const char *records_key(void);              /* what the present visit would be kept under; known after its first step */
/* The same for any other: an EvilPlay, whether all was as in the original, and what evil_rules said. */
const char *records_key_of(int play, int original, const char *rules);
/* Called when the present run is the quickest so far, with what it is kept under. */
extern void (*g_recordsBest)(int level, int stage, const char *rules);

#endif
