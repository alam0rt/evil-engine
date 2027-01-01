/* =============================================================================
 * surface.h  --  a part of the picture, seen in something that is not flat
 * =============================================================================
 * A packet like the game's own: it takes what has been drawn before it, turns it
 * upside down along a line and bends it by a table. What comes after it is in
 * front, and not in it.
 * ========================================================================== */
#ifndef PORT_SURFACE_H
#define PORT_SURFACE_H
#ifdef __cplusplus
extern "C" {
#endif

typedef struct SurfaceTable {
    unsigned texture;                   /* 0 at first; the renderer's               */
    int      w, h;
    const float *bend;                  /* w * h times: to the right and down in pixels, light, how much (0 to 1) */
    int      changed;                   /* set it when bend has new contents        */
    int      exact;                     /* 1 = it has large numbers, of which small parts count */
    const unsigned char *picture;       /* in place of bend: w * h times red, green, blue, alpha */
} SurfaceTable;

typedef struct SurfacePacket {
    unsigned tag;
    short x; unsigned char pad, code;
    short y, w, h;
    short line;                         /* the lowest line that is mirrored, at the top of this */
    short high;                         /* so many lines above it are, down to the bottom       */
    unsigned char tint[4];              /* 128 = as it is                           */
    unsigned char light[4];             /* the colour of the light in the table     */
    SurfaceTable *table;
    float glow;                         /* bright things get longer: 0 = not        */
} SurfacePacket;

void SetSurface(SurfacePacket *p);

/* A copy of the picture (WarpedGrid) on a net with places between the pixels. The
 * points go from left to right, then down. */
typedef struct MeshPoint { float x, y, u, v; } MeshPoint;
typedef struct MeshPacket {
    unsigned tag;
    unsigned char r, g, b, code;        /* 128 = as it is; the last bits are the game's */
    unsigned short tpage;
    short cols, rows;                   /* points                                   */
    const MeshPoint *points;
} MeshPacket;

void SetMesh(MeshPacket *p, int raw, int seeThrough);

/* A packet that draws itself, in game pixels, when its turn comes. `draw` has to leave OpenGL
 * as it was; spec/gpu_parts.h has what it needs for that. */
typedef struct OwnPacket {
    unsigned tag;
    unsigned char pad[3], code;
    void (*draw)(const struct OwnPacket *p);
} OwnPacket;
void SetOwn(OwnPacket *p, void (*draw)(const OwnPacket *p));

/* An additive sheet at its own depth in the ordering table. The fragment shader
 * gets coordinates in game pixels relative to the field and uLight (RGB, time).
 * uFlow is an RGBA table with its middle in that of the picture, addressed by
 * gl_TexCoord[0].zw; offX and offY move it, in cells. It is drawn smaller and
 * enlarged where the window has more than two pixels for one of the game's.
 * uNoise, if it asks for it: a table of random numbers, for clouds. The texel of a cell has those of the cell and of its
 * neighbours to the right, below, and below to the right: one look for what is worked out in between. It begins at
 * -NOISE_LEFT, -NOISE_TOP and repeats.
 * Keep the program for the lifetime of the renderer. */
enum { NOISE_W = 1024, NOISE_H = 512, NOISE_LEFT = 256, NOISE_TOP = 64 };
typedef struct LightProgram {
    const char *fragment;
    unsigned program;                   /* the renderer's: 0 at first, and if it cannot be used */
    int tried, places[9];
    const char *name;                   /* for budget.h */
} LightProgram;
enum { PILE_NONE, PILE_ON, PILE_LAST };
typedef struct SheetBox { int l, t, r, b; } SheetBox;
typedef struct LightPacket {
    OwnPacket own;
    LightProgram *shader;
    SurfaceTable *flow;
    SurfaceTable *painted;              /* uFumes: a picture besides, or 0 */
    float cell, offX, offY;
    float x, y, time, r, g, b;
    float pace;                         /* what `time` gains in a step, for the pictures between two; 0 = it waits */
    float paceX;                        /* and `x`, where `level` does not say it */
    const SurfaceTable *before;         /* `flow` one step ago, as large: between two steps it is on its way; or 0 */
    int covers;                         /* 0 = light, which is added. 1 = it hides what is behind it, by its alpha, which its
                                         * colour has been multiplied with */
    int air;                            /* 1 = and it is no thing of its own for a BeamPacket: it counts as what is behind it */
    int soft;                           /* 1 = one pixel for one of the game's is enough */
    int sharp;                          /* 1 = it is made of the game's own pixels, and drawn as finely as the window is: no edge of one is smoothed */
    float level, down;                  /* it goes with the level to the sides and down, also between two steps: 1 = as fast */
    int pile;                           /* PILE_...: with those that are drawn right before and after it, dots too, it becomes one small picture,
                                         * which is enlarged once: that costs more than all else. Only with `covers` and `soft`; and all have
                                         * the same `air` */
    float grow, much;                   /* uSize: so many times as large, and so much of it; 0 = 1 */
    float more[2];                      /* the rest of uSize, for what a shader wants */
    float fit, fitX, fitY;              /* FollowLayer: a place x is seen at fitX + fit * x; fit 0 = where it is */
    SheetBox only;                      /* on screen: there is nothing outside of that, which saves time. All 0 = it can be everywhere */
} LightPacket;
void SetLightField(LightPacket *p);
/* How finely light and shadows are worked out: so many pixels for one of the game's, 1 to 3; all that is not `soft`. */
extern int g_lightPixels;
/* Until the next call all that SetLightField and SetHaze begin is drawn with this layer (view.h): it keeps the places it has in the
 * original's 320x240 picture, however far the player has zoomed out. 0 = with none. */
void FollowLayer(void *grid);

/* What has been drawn so far, once more, through a fragment shader: hot air in front of it.
 * uScene is the picture, uFumes the table. gl_TexCoord[0] is the place in game pixels on the screen and
 * in the table; uShown margin and size of the picture, uFrom the screen's corner in the level and the time,
 * uTint cells and size of a cell. Where the shader discards, all stays as it is. */
typedef struct HazePacket {
    OwnPacket own;
    LightProgram *shader;
    SurfaceTable *fumes;
    int l, t, r, b;                     /* only there */
    float cell, offX, offY;
    float x, y, time;
    float slowX, slowY, pace;           /* between two steps: how much slower than the level it goes, 0 = with it; seconds in a step */
    int seen;                           /* not 0: it reads the picture from this line on; and two pixels for one of
                                         * the game's are enough, all of l, t, r, b is covered */
    float fit, fitX, fitY;              /* as in LightPacket */
    int air;                            /* preserve the layer underneath for lighting and shadows */
} HazePacket;
void SetHaze(HazePacket *p);

/* Many small squares of one colour each. x, y on screen; dx, dy: how far it came in the last step, beside the level. */
typedef struct Dot { float x, y, dx, dy; unsigned char size, r, g, b; } Dot;
typedef struct DotPacket {
    OwnPacket own;
    const Dot *dots;
    int count;
    float level, down;                  /* it goes with the level, 1 = as fast; down: up and down, 0 = as `level` */
    int pile;                           /* as in LightPacket */
} DotPacket;
void SetDots(DotPacket *p);

/* Drops that fly: thin lines that fade towards their end, and move on between two steps. x, y on screen, dx, dy in a step. */
typedef struct Line { float x, y, dx, dy, a; } Line;
typedef struct LinePacket {
    OwnPacket own;
    const Line *lines;
    int count;
    float r, g, b, wide, tail;          /* 0 to 1; as wide in game pixels, as long as it flies in so many steps */
} LinePacket;
void SetLines(LinePacket *p);

/* Lamps that shine on the tiles and sprites drawn after this packet, until the next one or the end of the picture. They
 * add to the tint of what they shine on, so black art stays black. Sprites are lit most at the edge towards a lamp,
 * see-through parts (flames) all over. x, y on screen; dx, dy: how far it came in the last step, beside the level. */
enum { LAMPS_MOST = 8 };
typedef struct Lamp { float x, y, dx, dy, reach, r, g, b, strong, was; } Lamp;     /* `was`: as strong one step ago */
typedef struct LampPacket {
    OwnPacket own;
    const Lamp *lamps;
    int count;
} LampPacket;
void SetLamps(LampPacket *p);

/* Tiles and sprites drawn after this packet are brighter, until the next one or the end of the picture: a tint of 64, half of what
 * is painted, counts as `half`; those below go with it, and those above the less the nearer they are to 128, which stays. With
 * `clear` the picture is first filled with that colour. Sprites alone can get another light: a tint of 64 is `sprites` then. */
typedef struct TonePacket {
    OwnPacket own;
    int half;                           /* 65 to 128; 0 = as they are from here on */
    int clear;
    unsigned char r, g, b;
    unsigned char sprites[3];           /* 0 = as the rest */
} TonePacket;
void SetTone(TonePacket *p);

/* A light far back in the picture, with real shadows: a ray goes out from it in each direction, and behind the first thing that
 * one meets it is dark. Four packets: one after each of what is behind the light, what stands far away, and the ground, and one
 * after all the rest (BEAMS_DRAW). What is drawn between two of them stands in the light's way, so nobody has to say what that is.
 * What is near throws a dark shadow on all behind it, what is far a weaker one on the backdrop only. The picture right at the
 * light says in which directions it shines the most: through a row of teeth it comes in beams. */
enum { BEAMS_BEHIND, BEAMS_FAR, BEAMS_GROUND, BEAMS_DRAW, BEAM_GLOWS = 24 };
typedef struct BeamGlow { short x, y, w, h, reach; float r, g, b; } BeamGlow;    /* its box on screen; so far it shines */
typedef struct BeamPacket {
    OwnPacket own;
    int what;
    float x, y, size;                   /* on screen; so many pixels wider the edge of a shadow gets with each: 0 = as sharp as it can be */
    float wayX, wayY;                   /* all its rays go this way; 1 long, and neither is 0 */
    float sun;                          /* the light itself is drawn, that bright; 0 = it is in the backdrop */
    float fade;                         /* so far behind a thing its shadow is half full of haze, or a little more */
    float body;                         /* up to so far from there it is seen itself, and no shadow is on it */
    float r, g, b;                      /* of the air in the light, 0 to 1 and more */
    float reach;                        /* so many pixels away it is half as strong */
    const BeamGlow *glows;              /* what gives light itself: it is not in the way of this one, and shines a little */
    int glowCount;
    const Dot *motes;                   /* dust that is only seen in this light; r = how bright it is */
    int moteCount;
    float dark;                         /* so much is left of what is behind, where no light gets, 0 to 1 */
    float hazeR, hazeG, hazeB;          /* and the haze there */
    /* Not 0: it comes in from outside the picture, in shafts that are about so many pixels apart, and x, y, size of the light, body and
     * sun are not used; `reach` is counted from the top of their layer. That goes with the level as `level` and `down` of a LightPacket. */
    float shafts, shaftX, shaftY, shaftGoX, shaftGoY, time, pace;
    /* Not 0: daylight from outside the picture, that strong, 0 to 1. x, y, size of the light, reach and sun are not used. What is near throws its
     * shadow down through the haze, most where that is thick. With this or `fans` shadows are soft, and those of small things soon gone. */
    float day;
    int fans;                           /* it comes towards us: its rays go out from x, y to all sides, not along `way` */
    float sky;                          /* 0 to 1: in the open air. Shade is cool, from the light of the sky, not red from haze; what is far keeps its shape in the light */
    float toneR, toneG, toneB;          /* so much is left of what is painted, 0 to 1: evening and night. Sprites keep more. All 0 = all */
    float bright;                       /* so much brighter is the backdrop, 1 = as it is painted */
    float blur;                         /* backdrop and what is far: blurred by so many pixels of the game */
    float black;                        /* near things: what is no lighter than that is black, 0 to 1 */
} BeamPacket;
void SetBeams(BeamPacket *p);

/* Water as a net of points in space, already where the eye sees them. What is below it
 * is seen through it. */
typedef struct NetPoint {
    float x, y;                         /* in the picture                           */
    float mapX, mapY, height, foam;
    float slopeX, slopeY, zero;
} NetPoint;
typedef struct NetPacket {
    unsigned tag;
    unsigned char pad[3], code;
    const NetPoint *points;
    const unsigned *index;              /* three for each triangle                  */
    int   count;
    const unsigned char *map;           /* 0 = no water here, whatever the net says */
    int   mapW, mapH, mapNumber;        /* another number: the map has changed      */
} NetPacket;

void SetNet(NetPacket *p);

#ifdef __cplusplus
}
#endif
#endif
