/* =============================================================================
 * vapour.h  --  what is in the air of a place, and what moves it
 * =============================================================================
 * game/vapour_places.cc has a row for each place with something in its air;
 * everywhere else nothing happens. game/vapour.cc watches the sprites there and
 * hands on what they do. All of this is in whole numbers and the same on the
 * PlayStation; vapour_render draws it, in pc/ or psx/.
 * ========================================================================== */
#ifndef VAPOUR_H
#define VAPOUR_H
#ifdef __cplusplus
extern "C" {
#endif

struct EvilEvent;

/* What a sprite does to the air besides moving through it. */
typedef struct VapourCue {
    unsigned sprite;
    short frame;            /* when this picture starts, or one of those below     */
    short down;             /* it pushes that much air down, in pixels per step    */
    short lift;             /* so many pixels above its middle                     */
} VapourCue;
enum { VAPOUR_DROPS = -1,   /* when its upper edge comes down: wings               */
       VAPOUR_CALM = -2 };  /* never, and it does not stir the air when it moves   */

/* A wind is there for all of the place. It comes and goes with the steps of the game, and is
 * the same each time. */
typedef struct VapourWind {
    short x, y;             /* in sixteenths of a pixel per step; positive y is down */
    short gust;             /* the strongest is so many percent more               */
    short every;            /* steps from one gust or lull to the next; 0 = none   */
    short sway;             /* it turns up and down by at most that much, percent  */
    short swirl;            /* hundredths: how much its eddies are kept alive      */
} VapourWind;
enum { VAPOUR_WEATHER = -1 };   /* every: the weather that everything else goes with, x at its hardest. Only on the PC */

/* What burns, in vapour_fires[]: a sprite, while it shows one of these pictures. */
typedef struct VapourFire {
    unsigned sprite;
    short first, last;
    short heat, soot;       /* in percent                                          */
    short up;               /* how fast it blows up, in pixels per step            */
    short part;             /* so much of its height smokes, from the top, in percent */
} VapourFire;
extern const VapourFire vapour_fires[];
extern const int vapour_fireCount;
/* Sprites that stand in the level, but only to be read: they do not move the air. Whatever keeps its place on
 * the screen, and what a mod draws over the picture, does not anyway. A mod that puts something in the
 * level only to show it adds its sprite. */
extern const unsigned vapour_shown[];
extern const int vapour_shownCount;

/* Loose grains in the air, by their number in pc/grains.c. */
enum { VAPOUR_NOTHING, VAPOUR_SNOW, VAPOUR_DUST, VAPOUR_EMBERS, VAPOUR_MOTES, VAPOUR_POLLEN, VAPOUR_FINE };      /* motes: only where a hard light falls on them (VapourBeam); fine: smaller, and none is seen while it lies */

typedef struct VapourPlace {
    unsigned char level, stage;         /* stage 0 = all of them. Level 0 = all without a row of their own */
    unsigned char r, g, b;
    short depth;            /* it is in front of what is that far back             */
    unsigned hide;          /* the layers it takes the place of, a bit for each:
                             * 1 = the first in the level's file; 0 = none         */
    const VapourCue *cues;
    int cueCount;
    /* 0 = far behind the level, like clouds. 1 = the air in which Klaymen is: the level's walls
     * stop it, and what lands or bursts there pushes it. What follows is only for that. */
    unsigned char among;
    unsigned char grains;
    short grainCount;
    VapourWind wind;
    unsigned char fires;    /* 1 = what burns there heats the air and smokes */
    /* Fog on the floors, in the light of r, g, b: how thick, in percent (more than 100 is well), and so many pixels high. */
    short fog, fogHigh;
    unsigned char flakes;   /* 1 = its grains are the flakes of the level's own layers of snow, see VapourSnow */
    /* For maps, in percent; 0 = as it always is, and stir and large: less than 0 = none. */
    short fogSize, fogSpeed;
    short stir;             /* how much whoever moves stirs it                     */
    short large;            /* so many of its grains are                           */
    /* Not `among`: how fast it changes, and goes by when the camera moves, in percent; 0 = 100. stir < 0: nobody stirs it. */
    short pace;
} VapourPlace;

extern const VapourPlace vapour_places[];
extern const int vapour_placeCount;

/* Position on screen, impulse in pixels per step. Positive y is down. */
typedef struct Puff { short x, y, dx, dy, flap, burst; } Puff;  /* burst: away from there on all sides */
typedef struct Fire { short x, y, w, h, heat, soot, up, part; } Fire;         /* what is seen of it, on screen */
enum { MAX_PUFFS = 16, MAX_FIRES = 24 };

enum { MAX_LIFTS = 3, MAX_INSIDE = 6 };       /* seen at once; and who is in or near them */
typedef struct Inside { short x, y, w, h; } Inside;

/* Origin in eighths of a game pixel, time in game steps. */
typedef struct VapourField {
    int x, y;
    unsigned time;
    unsigned clock;         /* the time that its light goes by, in 256ths of a step: slower than the game's with `pace` */
    unsigned char r, g, b;
    unsigned char lit[3];   /* how the level lights its sprites, 128 = as they are  */
    int windX, windY;       /* now, in 1/256 of a pixel per step                    */
    unsigned char burning, foggy;   /* the player wants them, and this place has them */
    const VapourPlace *place;
    int count;
    Puff puffs[MAX_PUFFS];
    int fireCount;
    Fire fires[MAX_FIRES];
    int liftCount;          /* columns of air that goes up, as high as the level: where on the screen */
    short lifts[MAX_LIFTS];
    short liftWide;         /* so far to each side they take the air along */
    int insideCount;
    Inside inside[MAX_INSIDE];
} VapourField;
const VapourField *vapour_air(void);    /* 0 = the air is not worked out now */

/* What the level is made of, as the game has it: pointers into its memory, for now only.
 * All sizes in tiles of 16 pixels. */
typedef struct VapourGround {
    int x, y, w, h;
    const unsigned char *kinds;         /* w * h; 0 = there is none                 */
    int artX, artY, artW, artH;
    const unsigned short *art;          /* the ground's pictures, 0 = nothing drawn */
    int startX, startY;                 /* where Klaymen comes in, in pixels        */
} VapourGround;
void vapour_look(VapourGround *out);
int vapour_height(int kind, int x);     /* of the ground in a tile, at x in it, 0 to 16 */

/* ---- for the calls that ../patches.py puts into the game ------------------ */
extern int vapour_collect;
void evil_vapour_event(const struct EvilEvent *e);
void vapour_stage(int level, int stage);    /* its layers are made next            */
void vapour_layer(int number, void *grid, int among);  /* among: it moves with the level */
void vapour_begin(void *world);
void vapour_sprite(void *entity);
int vapour_depth(void *world);              /* 0 = nothing to draw                 */
int vapour_hides(void *grid);
void vapour_lit(void *world, void *item);    /* the light on it; at last with 0    */
void vapour_draw(void);
void vapour_before(void *grid);             /* it is drawn next                    */
void vapour_wind(const VapourWind *w, unsigned time, int *x, int *y);

/* ---- mist on a lake, in the place of strips that the level lays over it ------
 * Each strip is replaced where it was, so what stood before or behind it still does. */
enum { LAKE_STRIPS = 4 };
typedef struct VapourLake {
    unsigned char level, stage;
    unsigned char strips[LAKE_STRIPS];      /* its layers, the furthest first       */
    short down;                             /* so many pixels lower than in the first part */
    unsigned char r, g, b;
    /* Its water, in the still picture at the back (layer 0): the far shore, the first line that is nothing but
     * water, the last that is painted; and the colour of the deep. For Ynt Eggs: that of
     * a cloud in the shade, a little darker than the sky. */
    short shore, line, last;
    unsigned char deep[3];
    unsigned char also;                     /* not Ynt Eggs, a setting of its own: its strips stay, and the mist
                                             * lies between them; ALSO_WATER = and its water mirrors what is above */
    unsigned char sky;                      /* clouds hang down to about this line, over what stands far away; 0 = none.
                                             * ALSO_SKY: 1 = they go up and down at speeds of their own;
                                             * ALSO_HEAPS: 1 = a lake at the height of the platforms,
                                             * whose banks are the level's own painted clouds (`paintings`); r, g, b: percent of their colours */
    unsigned char at;                       /* the water lies before this layer, and over what is behind it */
    unsigned char thick;                    /* 1 = the mist is high, and curls. ALSO_HAZE: so many percent of it, and without rays of light; 0 = all.
                                             * A lake of painted clouds: so many percent paler, as by moonlight */
    unsigned short hide;                    /* layers it takes the place of, a bit for each */
    short size, speed, much;                /* for maps, ALSO_SKY and ALSO_HAZE, in percent; size and much: 0 = 100.
                                             * speed is so much more or less than always; less than -100 = the other way */
} VapourLake;
enum { ALSO_MIST = 1, ALSO_WATER, ALSO_POOL,     /* a pool: its mirror image is painted */
       ALSO_WOODS,                             /* no water: mist between the rows of trees, each strip before its layer */
       ALSO_SKY,                              /* clouds as in Ynt Eggs at every height, each strip before its layer */
       ALSO_HAZE,
       ALSO_HEAPS };                            /* round heaps of cloud to the horizon, as Ynt Eggs' clouds in the wind */
/*                           /* damp air between rows of plants, the thicker the further back */
enum { NO_STRIP = 255 };
/* A wood, or another place in the rain: the lifts, which are a layer of its own (NO_STRIP = none), and rain, before two of its layers. 0 = none.
 * The layers they take the place of are in `hide` of its VapourLake. */
typedef struct VapourWoods {
    unsigned char level, stage, lifts, rainFar, rainNear;
    unsigned char r, g, b;                  /* the rain, in percent */
} VapourWoods;
enum { LIFTS = 8 };
int lake_lifts(short *x, short *wide);                   /* those that are seen; how many */
/* Ynt Death Garden: wide columns of steam that lift him, painted on two layers, one behind the level and one in front of it. NO_STRIP = none.
 * x as if they went with the level; alone: there is no other layer of it, so this one is thicker. He has to find them. */
typedef struct VapourSteams { unsigned char level, stage, far, near; } VapourSteams;
void vapour_steams(int near, int alone, const VapourField *air, const short *x, int count, int camX, int camY, unsigned time, void *ot, int buffer);
void vapour_lifts(const VapourWoods *w, const VapourField *air, const short *x, int count, int camX, int camY, unsigned time, void *ot, int buffer);
/* Who stands in the rain: where on the screen, in the level or on its way through it. */
typedef struct VapourBody { short x, y, w, h; } VapourBody;
enum { BODIES = 48 };
int lake_rains(void);                       /* 1 = tell lake_body of each sprite */
void lake_dry(void);                        /* a new step: nobody yet */
void lake_body(int x, int y, int w, int h);
int lake_bodies(VapourBody *out);           /* the sprites of this step, BODIES at most */
/* Snow that is painted on two layers, one behind the level and one in front of it: their flakes, each by itself. */
typedef struct VapourSnow { unsigned char level, stage, far, near; } VapourSnow;
/* Ynt Death Garden: pollen before row 0, 1 or 2 of its plants, or before everything. light: as that of vapour_garden_light. */
enum { POLLEN_FRONT = 3 };
void vapour_pollen(int row, int light, int camX, int camY, unsigned time, void *ot, int buffer);
void vapour_fireflies(int row, int much, int camX, int camY, unsigned time, void *ot, int buffer);         /* the same rows; much: in percent */
void vapour_follow(void *grid);             /* what is drawn next belongs to that layer, also when the player has zoomed out; 0 = to none */
void vapour_whole(int whole);               /* zoomed out, all of this scene stays in view, from its sky to its ground */
void lake_front(void *item);                /* it is drawn next, from front to back; at last 0 */
void vapour_no_flakes(void);
unsigned *vapour_flakes_room(int dots);     /* for the picture they are cut out of; the console has none */
int  vapour_has_flakes(int near);
void vapour_flakes(int near, unsigned *rgb, int w, int h);      /* 0xBBGGRR, 0 = nothing; it is used up */
void vapour_snow(int near, int camX, int camY, int scroll, unsigned time, void *ot, int buffer);
void vapour_rain(int near, const VapourWoods *w, const VapourBody *bodies, int count, int camX, int camY, unsigned time, void *ot, int buffer);
/* Falls painted in layer 0: they run. `at` as above, their first line, and the colour of light in them. */
typedef struct VapourFalls { unsigned char level, stage, at, top, r, g, b; } VapourFalls;
/* Strips that the level leaves where they are when the camera moves. They go with it now, by so many
 * thousandths, the nearer the more, and sink when it rises. */
typedef struct VapourStrip { unsigned char level, layer; short side, sink; } VapourStrip;
/* Smoke that drifts: a layer of ribbons. size: 0 = small and far, 2 = in front of all. */
typedef struct VapourWisps { unsigned char level, stage, layer, size, r, g, b; } VapourWisps;
extern const VapourLake vapour_lakes[];
extern const int vapour_lakeCount;
struct EvilAirMap;
void lake_stage(int level, int stage, const struct EvilAirMap *map);     /* map: of a player's, or 0; the level is then that it is made of */
extern int vapour_own;                      /* 1 = that map says itself what is in its air, so the settings do not */
void lake_layer(int number, void *grid);
int  lake_back(int level, int colour);      /* what is where no layer has a tile */
int  lake_hides(void *grid);                /* it is replaced now */
void lake_speeds(int number, int *side, int *sink);     /* how fast a layer goes with the camera, 0x10000 = as it does */
void *lake_tint(int number, void *tint);    /* its colours */
void lake_draw(void *grid);                 /* it would be drawn now */
int  vapour_lake_wanted(void);
int  vapour_also_wanted(void);
/* Ynt Death Garden: all its tints are 64, half of what is painted. What they count as now, 64 = as they are. */
int  vapour_garden_light(void);
void vapour_tone(int half, const unsigned char *sprites, int back, int r, int g, int b, void *ot, int buffer);     /* for what is drawn from here on; sprites: what 64 is for them, 0 = as for the rest; back: first all is that colour */
void lake_tone(void *item);                 /* it is drawn next, from front to back; at last 0 */
int  vapour_gusts_wanted(void);              /* in Worm Graveyard; Ynt Eggs always has them */
/* x, down: where its layer is; slowX, slowY: how much slower than the level that goes, 0 = with it, 1 = it stands still. */
/* goX, goY: how fast its layer goes with the camera, 0x10000 = as it does. No floats here: the console has none. */
/* Monk Rushmore: large clouds that drift past the far mountain, which is that layer; alone = there is none. Their colour and wind are those of the sea.
 * front: those before it, or those behind. x, y: where on the screen it is. */
/* A little of the lake of clouds that goes through a tower: the places in the level that it comes past, 180 by 180 pixels at most, and how wide it is
 * there. The floor or the wall is to its left. From place `outside` on it is before
 * the front wall, which else hides it; 0 = nowhere. Colour in percent. */
enum { STREAM_POINTS = 16 };
typedef struct VapourStream { unsigned char level, stage, r, g, b, count, outside, sometimes; struct { short x, y; unsigned char wide; } at[STREAM_POINTS]; } VapourStream;
/* sometimes: 1 = it is there only now and then: what comes down again into the stream that it is from. */
void vapour_stream(int n, const VapourStream *from, int outside, int camX, int camY, unsigned time, void *ot, int buffer);     /* n: 0 for the first of them, and so on */
/* The painted clouds that the banks of such a lake are made of: PAINTINGS of them, the far one first. Room for one of that size, for its colours (red lowest, 255 << 24
 * = there is something), or 0; it is there from then on, until vapour_no_paintings. */
enum { PAINTINGS = 2 };
unsigned *vapour_painting(int which, int w, int h);
int  vapour_has_paintings(void);
void vapour_no_paintings(void);
void vapour_stands(const unsigned char *much, int count);       /* for each column of tiles of the level, how much stands in the clouds there, in percent; count 0 = nothing */
void lake_ground(void);                     /* before the level's own layer, and behind who walks there */
typedef struct VapourShroud { unsigned char level, stage, layer, alone; } VapourShroud;
/* A lid of clouds over the painted sky, which ends at y; its layer is the sky. */
void vapour_lid(const VapourLake *sea, int y, int camX, unsigned time, void *ot, int buffer);
void vapour_shroud(const VapourLake *sea, int front, int alone, int x, int y, int camX, unsigned time, void *ot, int buffer);
void vapour_falls(const VapourFalls *f, int camX, int camY, int goX, int goY, unsigned time, void *ot, int buffer);
void vapour_wisps(const VapourWisps *w, int x, int y, unsigned time, void *ot, int buffer);
void vapour_lake(const VapourLake *lake, int strip, int down, int sinks, int side, int camX, unsigned time, void *ot, int buffer);

enum { STEAMS = 7 };
typedef struct VapourSteam {                /* where they are now                   */
    short x[STEAMS], seed[STEAMS];     /* seed: in tenths */
    int count, wide, foot;
    short r, g, b;                          /* 256 = all of it */
} VapourSteam;
typedef struct VapourWater {                /* where something runs into it, and makes rings */
    VapourSteam from[1];
    int count;
} VapourWater;
void vapour_water(const VapourLake *lake, const VapourWater *with, int down, int camX, unsigned time, void *ot, int buffer);

/* ---- a hard light in the backdrop, with real shadows -------------------------
 * The backdrop stands still, so the light does too: x, y on the screen, and a shadow's edge gets wider
 * by `size` hundredths of a pixel with each, and `fade` pixels on much of it is haze again; the light is seen itself up to `body` pixels from there. Colour of the
 * air in it in percent; so many pixels away it is half as strong; so many percent are left of the backdrop in the dark,
 * and the haze there has a colour of its own. */
typedef struct VapourBeam { unsigned char level, stage; short x, y, wayX, wayY, size, fade, body, r, g, b, reach, dark, hazeR, hazeG, hazeB, sun, shafts, day, fans, sky, toneR, toneG, toneB, moon, bright, blur, black; } VapourBeam;    /* sun: none is painted there, so it is drawn, that bright in percent */
/* fans: it comes towards us, so shadows go out from x, y to all sides. */
/* bright: so many percent more light in the backdrop itself. blur: what is far is seen through so much haze that it is blurred, by tenths of a
 * pixel. black: what is that dark (of 255) in the level itself counts as black. */
/* moon: not 0 = that of Soar Head stands there, so many pixels wide. */
/* tone: so many percent are left of all that is painted, for the evening and the night; all 0 = as it is. */
/* sky: in the open air, so far in percent: the sky lights what is in the shade, which is cooler then and not as dark. */
/* day: not 0 = daylight from above, that strong in percent; x, y, reach and sun are not used. */
/* shafts: not 0 = it comes in from above, in shafts, in the place of that layer of flat ones, and goes with the camera as that did. */
extern const VapourBeam vapour_beamsOf[];
extern const int vapour_beamCount;
void beams_stage(int level, int stage);
void beams_layer(int number, int own, void *grid);      /* own: its number in the level that is played, if that is a map */
int  beams_hides(void *grid);
void beams_begin(void);                      /* a new step */
void beams_see(void *entity);               /* a sprite in the level: does it shine? */
void beams_before(void *item, void *ground); /* it is drawn next, from front to back; at last 0 */
int  beams_here(void);
void beams_tone(unsigned char *rgb);        /* a colour of the picture, as the evening or the night leaves it */
/* Far behind a level more of it, made by the map generator, many times smaller, so that it goes on and on (pc/far_halls.c, game/vapour_halls.cc). */
enum { HALLS_DEEP = 8 };
typedef struct VapourHall {
    unsigned char before, small, haze;      /* in front of which painted layer, so it has to be the slower one of the two behind; so many times smaller; how much haze is before it, in percent, below 100 */
    unsigned char apart, shine;             /* lamps: one to so many tiles of floor, 0 = none; so far they shine, in pixels */
    unsigned char seed, empty;              /* seed 0: no map of the generator, but the part itself, with its ground in the row `open`; how much of it is empty: 127 = about half */
    unsigned char folk;                     /* one of them to so many tiles of floor, 0 = none */
    short wide, high, open;                 /* of the map, in tiles; round which row a gorge is left free, 0 = none */
    short pace, x, y;                       /* how fast it goes with the camera, in thousandths; which place of it is at the top left when the camera is */
    unsigned char strip;                    /* not 0: one long line of platforms, within so many rows. Then y is where on screen it stands
                                             * while the camera is in the middle: the horizon is the same in high and low parts */
    short rise;                             /* and so fast it goes up and down, in thousandths */
    unsigned char bank;                     /* clouds that drift by in front of it: how much of it they cover, in percent, below 100; 0 = none. Not where there is a hard light: they would stand in its way */
    unsigned char mine;                     /* 1 = with ropes, ladders and lifts from one to the next, as in a mine */
    unsigned char only;                     /* seed 0: nothing but this painted layer, counted from 1; what stands there goes on down into the mist, from the row `open` on. Then `empty` is how many rows of air are above the layer, and what hangs from its top goes on up there */
} VapourHall;
typedef struct VapourHalls {
    unsigned char level, stage;             /* stage 0 = all */
    char id[5];                             /* of whose platforms, by its name on the disc, and of which part */
    unsigned char part, r, g, b, lamps, glow; /* the haze and what light there is, in percent; the lamps: 0 = fire, 1 = green, 2 = violet, 3 = none, it is day; and how much of that comes up from below, to 20 */
    unsigned walk, work;                    /* sprites of who lives there: one that runs to the left, one that stands; 0 = nobody */
    unsigned fire;                          /* and what bursts out of the floor now and then, or 0 */
    const char *what;                       /* said while they are built */
    unsigned hide;                          /* a bit for each painted layer that they take the place of; without that of layer 0 the sky is seen between them */
    VapourHall halls[HALLS_DEEP];           /* the furthest first; small 0 = there is none */
    short murk, murkR, murkG, murkB;        /* fog in front of them all, that swirls: how thick and in which colour, in percent; 0 = none */
} VapourHalls;
/* last: no other hall is drawn right in front of it. */
void vapour_hall(const VapourHalls *v, int depth, int last, void *layer, int camX, int camY, int middle, unsigned time, void *ot, int buffer);     /* middle: camY in the middle of the level */
void vapour_murk(const VapourHalls *v, void *layer, int camX, int camY, int middle, unsigned time, void *ot, int buffer);
void vapour_halls_ready(const VapourHalls *v);      /* builds what is not there yet, with a loading picture */
void halls_stage(int level, int stage);
void halls_layer(int number, void *grid);
void halls_draw(void *grid);                /* before that layer is drawn */
int  halls_hides(void *grid);
int  lake_shore(void);                      /* so many pixels lower the horizon is, where a lake of clouds has one */
int  vapour_beams_wanted(void);
typedef struct VapourGlow { short x, y, w, h, reach, r, g, b; } VapourGlow;   /* on screen; percent */
enum { MAX_GLOWS = 24 };
/* backdrop: the layer that the light is painted on. */
void vapour_moon(void *sky, int x, int y, int size, void *ot, int buffer);
void vapour_beams(const VapourBeam *b, void *backdrop, const VapourGlow *glows, int count, int what, void *ot, int buffer);     /* what has been drawn: BEAMS_... in surface.h */
/* After the last of them: where in the layer the screen begins, how far apart they are; goX, goY as for vapour_falls. */
void vapour_shafts(int x, int y, int apart, int goX, int goY, unsigned time, int buffer);

/* ---- what pc/ and psx/ have to say ---------------------------------------- */
/* What shines on what is near it, in the level's pixels; the colour in percent. */
enum { MAX_LAMPS = 8 };
typedef struct VapourLamp { short x, y, sudden, reach, r, g, b; } VapourLamp;
typedef struct VapourShine { unsigned sprite; unsigned char first, last, sudden; short reach, r, g, b; } VapourShine;
extern const VapourShine vapour_shines[];
extern const int vapour_shineCount;
typedef struct VapourNook { short level, type, up, reach, r, g, b; } VapourNook;
extern const VapourNook vapour_nooks[];
extern const int vapour_nookCount;
typedef struct VapourDim { short level, part; } VapourDim;
extern const VapourDim vapour_dims[];      /* the last is for all others       */
int lamps_begin(int level, unsigned time, int paused);
void lamps_see(void *entity);
void lamps_before(void *item, void *ground);
int vapour_lamps_wanted(void);
int vapour_haze_wanted(void);
/* A flock of birds that passes before a layer: so many seconds from one to the next, as many birds at most, a third of how wide
 * one is, so many pixels in a second, between which lines of the screen, and their colour. With an egg (its middle and half
 * its size), which is painted on the layer, they stay and circle it. wide: not 0 = near enough
 * to have their own colours: so many pixels wide, and r, g, b is their tint. pace: not 0 = so many percent as fast as the level, not as the layer. ynts: 1 = the green flying
 * Ynts, 2 = swarms of bees that stay. */
typedef struct VapourBirds { unsigned char level, stage, layer, every, most, span, speed, top, low, r, g, b, eggX, eggY, eggWide, eggHigh, wide, pace, ynts; } VapourBirds;
int vapour_birds_wanted(void);
void vapour_birds(int near, const VapourBirds *f, int camX, int camY, int scrollX, int scrollY, unsigned time, void *ot, int buffer);
void vapour_lamps(const VapourLamp *lamps, int count, int where, unsigned time, int camX, int camY, void *ot, int buffer);
int vapour_wanted(int among);
int vapour_fire_wanted(void);
int mage_storm_wanted(void);
void mage_draw(unsigned time, int spell, int x, int y, void *ot, int buffer);
int vapour_fog_wanted(int level);
int vapour_test_counters(void);           /* 1 = a test wants the whole HUD to be seen */
const VapourPlace *vapour_elsewhere(int level, int stage);   /* for a stage without a row, or 0 */
/* A mod with a map of its own may have this: what is in its air, or 0. It can change r, g, b and depth while it is played. */
const VapourPlace *vapour_guest(int level, int stage);        /* weak, see game/vapour.cc */
const VapourPlace *vapour_guest_mode(int level, int stage);   /* the same, for a map with a mode (mods/modes) */
void vapour_render(const VapourField *field, void *ot, int buffer);
void vapour_front(const VapourField *field, void *ot, int buffer);  /* before the level's ground */
void vapour_grid(const VapourField *field, void *ot, int buffer);  /* the console's */

#ifdef __cplusplus
}
#endif
#endif
