////////// BEGIN AI-GENERATED CODE //////////
// render.c -- draws everything that moves (blocks, pigs, bird, bands, effects, score) on top
// of the background, which is drawn once and copied in each frame (see Scenery below).
// Shapes are flat colors with black outlines, and can be drawn at any angle.
#include "render.h"
#include "gfx.h"
#include "game.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#define OUTLINE BLACK

// ---------------------------------------------------------------------
// Body-space helpers: (lx, ly) is a point relative to a body's centre, in the
// body's own rotated frame.
// ---------------------------------------------------------------------
typedef struct { float x, y, co, si; } xf_t;

static inline float wx(const xf_t *t, float lx, float ly) { return t->x + lx * t->co - ly * t->si; }
static inline float wy(const xf_t *t, float lx, float ly) { return t->y + lx * t->si + ly * t->co; }

static void lline(const xf_t *t, float lx0, float ly0, float lx1, float ly1, char c) {
    gfx_line(gfx_round(wx(t, lx0, ly0)), gfx_round(wy(t, lx0, ly0)),
             gfx_round(wx(t, lx1, ly1)), gfx_round(wy(t, lx1, ly1)), c);
}

static void ldisc(const xf_t *t, float lx, float ly, float r, char c) {
    gfx_disc(wx(t, lx, ly), wy(t, lx, ly), r, c);
}

static void ltri(const xf_t *t, float x0, float y0, float x1, float y1, float x2, float y2, char c) {
    gfx_tri(wx(t, x0, y0), wy(t, x0, y0), wx(t, x1, y1), wy(t, x1, y1), wx(t, x2, y2), wy(t, x2, y2), c);
}

// Corners of a centred box with half-size (hw, hh).
static void lbox(const xf_t *t, float hw, float hh, float q[4][2]) {
    q[0][0] = wx(t, -hw, -hh); q[0][1] = wy(t, -hw, -hh);
    q[1][0] = wx(t,  hw, -hh); q[1][1] = wy(t,  hw, -hh);
    q[2][0] = wx(t,  hw,  hh); q[2][1] = wy(t,  hw,  hh);
    q[3][0] = wx(t, -hw,  hh); q[3][1] = wy(t, -hw,  hh);
}

static unsigned hash(unsigned n) {
    n ^= n >> 15; n *= 0x2c1b3c6dU;
    n ^= n >> 12; n *= 0x297a2d39U;
    n ^= n >> 15;
    return n;
}

// ---------------------------------------------------------------------
// Blocks
// ---------------------------------------------------------------------

// A jagged crack from one long edge toward the other. `seed` picks where.
static void crack(const xf_t *t, float hw, float hh, unsigned seed, char c) {
    unsigned h = hash(seed);
    bool along_x = hw >= hh;                       // cracks run across the short side
    float span = along_x ? hw : hh, thick = along_x ? hh : hw;
    float p0 = ((float)(h % 200) / 100.0f - 1.0f) * span * 0.75f;
    float j1 = ((float)((h >> 8) % 100) / 50.0f - 1.0f) * 3.0f;
    float j2 = ((float)((h >> 16) % 100) / 50.0f - 1.0f) * 3.0f;
    float a = -thick, b = -thick * 0.25f, d = thick * 0.35f, e = thick;
    if (h & 0x1000000) { a = -a; b = -b; d = -d; e = -e; }   // start from either edge
    if (along_x) {
        lline(t, p0, a, p0 + j1, b, c);
        lline(t, p0 + j1, b, p0 + j2, d, c);
        if (h & 0x2000000) lline(t, p0 + j2, d, p0 + j1 - j2, e, c);
    } else {
        lline(t, a, p0, b, p0 + j1, c);
        lline(t, b, p0 + j1, d, p0 + j2, c);
        if (h & 0x2000000) lline(t, d, p0 + j2, e, p0 + j1 - j2, c);
    }
}

static void draw_block(const obj_t *o, int idx) {
    const xf_t t = { o->x, o->y, o->co, o->si };
    float q[4][2];

    lbox(&t, o->hw, o->hh, q);
    gfx_quad(q, OUTLINE);

    float hw = o->hw - 1.5f, hh = o->hh - 1.5f;       // inside the outline
    lbox(&t, hw, hh, q);
    bool wide = hw >= hh;
    char crack_color = OUTLINE;

    switch (o->mat) {
    case MAT_WOOD:
        gfx_quad(q, DARK_ORANGE);
        // lit top + left edges
        lline(&t, -hw + 1, -hh + 1, hw - 1, -hh + 1, ORANGE);
        lline(&t, -hw + 1, -hh + 1, -hw + 1, hh - 1, ORANGE);
        // wood grain: dashes along the length
        if (wide) {
            for (float u = -hw + 5; u < hw - 6; u += 9) {
                float v = ((int)(u + hw) / 9 & 1) ? hh * 0.3f : -hh * 0.1f;
                lline(&t, u, v, u + 4, v, ORANGE);
            }
        } else {
            for (float v = -hh + 5; v < hh - 6; v += 9) {
                float u = ((int)(v + hh) / 9 & 1) ? hw * 0.3f : -hw * 0.1f;
                lline(&t, u, v, u, v + 4, ORANGE);
            }
        }
        break;

    case MAT_STONE:
        gfx_quad_mix(q, WHITE, BLACK, 6);              // black/white dither reads as grey
        lline(&t, -hw + 1, -hh + 1, hw - 1, -hh + 1, WHITE);
        lline(&t, -hw + 1, -hh + 1, -hw + 1, hh - 1, WHITE);
        lline(&t, -hw + 1, hh - 1, hw - 1, hh - 1, OUTLINE);   // shaded bottom + right
        lline(&t, hw - 1, -hh + 1, hw - 1, hh - 1, OUTLINE);
        for (unsigned k = 0; k < 3; k++) {             // a few pits
            unsigned h = hash((unsigned)idx * 31 + k);
            float u = ((float)(h % 200) / 100.0f - 1.0f) * (hw - 3);
            float v = ((float)((h >> 9) % 200) / 100.0f - 1.0f) * (hh - 3);
            lline(&t, u, v, u + 1, v, OUTLINE);
        }
        break;

    case MAT_ICE:
        gfx_quad(q, CYAN);
        lline(&t, -hw + 1, hh - 1, hw - 1, hh - 1, LIGHT_BLUE);    // shaded bottom + right
        lline(&t, hw - 1, -hh + 1, hw - 1, hh - 1, LIGHT_BLUE);
        lline(&t, -hw + 1, -hh + 1, hw - 1, -hh + 1, WHITE);       // shiny top + left
        lline(&t, -hw + 1, -hh + 1, -hw + 1, hh - 1, WHITE);
        {   // diagonal glints near the top-left corner
            float g = (hw < hh ? hw : hh) * 1.3f;
            if (g > 5.0f) {
                lline(&t, -hw + 2, -hh + 2 + g, -hw + 2 + g, -hh + 2, WHITE);
                lline(&t, -hw + 2, -hh + 5 + g, -hw + 5 + g, -hh + 2, WHITE);
            }
        }
        crack_color = BLUE;
        break;

    default:
        break;
    }

    // cracks show up as it takes damage
    float hp = o->health / o->max_health;
    if (hp < 0.75f) crack(&t, hw, hh, (unsigned)idx * 7 + 1, crack_color);
    if (hp < 0.50f) crack(&t, hw, hh, (unsigned)idx * 7 + 2, crack_color);
    if (hp < 0.25f) crack(&t, hw, hh, (unsigned)idx * 7 + 3, crack_color);
}

// ---------------------------------------------------------------------
// Pigs
// ---------------------------------------------------------------------
typedef struct {
    float look_x, look_y;   // where to look (world coords)
    bool  has_target;       // look at (look_x, look_y) and act worried
    bool  blink;
} mood_t;

static void draw_pig(const obj_t *o, const mood_t *m) {
    const xf_t t = { o->x, o->y, o->co, o->si };
    const float r = o->r;
    const bool hurt = o->health < o->max_health * 0.6f;
    const bool boss = r >= 12.5f;

    // ears + head outline
    ldisc(&t, -0.62f * r, -0.80f * r, 0.30f * r + 1.5f, OUTLINE);
    ldisc(&t,  0.62f * r, -0.80f * r, 0.30f * r + 1.5f, OUTLINE);
    gfx_disc(o->x, o->y, r + 1.5f, OUTLINE);
    ldisc(&t, -0.62f * r, -0.80f * r, 0.30f * r, GREEN);
    ldisc(&t,  0.62f * r, -0.80f * r, 0.30f * r, GREEN);
    ldisc(&t, -0.62f * r, -0.80f * r, 0.13f * r, MED_GREEN);
    ldisc(&t,  0.62f * r, -0.80f * r, 0.13f * r, MED_GREEN);

    // head: darker rim on the lower right, lit from the upper left
    gfx_disc(o->x, o->y, r, MED_GREEN);
    gfx_disc(o->x - 0.09f * r, o->y - 0.11f * r, 0.90f * r, GREEN);

    // crown for the big one
    if (boss) {
        ltri(&t, -0.55f * r, -0.88f * r, 0.55f * r, -0.88f * r, 0.0f, -1.62f * r, OUTLINE);
        ltri(&t, -0.62f * r, -0.84f * r, -0.05f * r, -0.84f * r, -0.50f * r, -1.50f * r, OUTLINE);
        ltri(&t,  0.62f * r, -0.84f * r,  0.05f * r, -0.84f * r,  0.50f * r, -1.50f * r, OUTLINE);
        ltri(&t, -0.42f * r, -0.92f * r, 0.42f * r, -0.92f * r, 0.0f, -1.46f * r, YELLOW);
        ltri(&t, -0.52f * r, -0.90f * r, -0.12f * r, -0.90f * r, -0.44f * r, -1.36f * r, YELLOW);
        ltri(&t,  0.52f * r, -0.90f * r,  0.12f * r, -0.90f * r,  0.44f * r, -1.36f * r, YELLOW);
    }

    // eyes
    float ex = 0.40f * r, ey = -0.22f * r;
    float er = (m->has_target ? 0.31f : 0.27f) * r;        // wide-eyed when worried
    if (er < 2.2f) er = 2.2f;
    float lx = 0.0f, ly = 0.0f;                             // pupil offset (world)
    if (m->has_target) {
        float dx = m->look_x - o->x, dy = m->look_y - o->y;
        float d = sqrtf(dx * dx + dy * dy);
        if (d > 1.0f) { lx = dx / d * er * 0.42f; ly = dy / d * er * 0.42f; }
    }
    if (hurt) {   // purple bruise around the (closed) right eye
        float bx = wx(&t, ex, ey), by = wy(&t, ex, ey);
        gfx_disc_blend(bx, by, er + 2.5f, DARK_BLUE, 6);   // soft dark edge fading into the green
        gfx_disc(bx, by, er + 1.5f, DARK_BLUE);
        gfx_disc_blend(bx, by, er + 1.5f, MAGENTA, 8);     // blue + magenta dots = deep purple
    }
    for (int side = -1; side <= 1; side += 2) {
        float cx = wx(&t, side * ex, ey), cy = wy(&t, side * ex, ey);
        bool closed = m->blink || (hurt && side > 0);
        if (closed) {
            lline(&t, side * ex - er, ey, side * ex + er, ey, OUTLINE);
            lline(&t, side * ex - er, ey + 1, side * ex + er, ey + 1, OUTLINE);
        } else {
            gfx_disc(cx, cy, er + 0.8f, OUTLINE);
            gfx_disc(cx, cy, er, WHITE);
            gfx_disc(cx + lx, cy + ly, er * 0.50f, OUTLINE);
        }
    }

    // snout
    float sx = wx(&t, 0.0f, 0.32f * r), sy = wy(&t, 0.0f, 0.32f * r);
    gfx_ellipse_rot(sx, sy, 0.46f * r + 1.2f, 0.31f * r + 1.2f, t.co, t.si, OUTLINE);
    gfx_ellipse_rot(sx, sy, 0.46f * r, 0.31f * r, t.co, t.si, GREEN);
    float nr = 0.09f * r < 1.0f ? 1.0f : 0.09f * r;
    ldisc(&t, -0.17f * r, 0.32f * r, nr, DARK_GREEN);
    ldisc(&t,  0.17f * r, 0.32f * r, nr, DARK_GREEN);

    // little "o" mouth when worried
    if (m->has_target) ldisc(&t, 0.0f, 0.76f * r, 0.13f * r < 1.2f ? 1.2f : 0.13f * r, OUTLINE);
}

// ---------------------------------------------------------------------
// Bird
// ---------------------------------------------------------------------
typedef enum { BIRD_IDLE, BIRD_BLINK, BIRD_FLYING, BIRD_OUCH } bird_face_t;

static void draw_bird(float x, float y, float rot, bird_face_t face) {
    const float R = BIRD_RADIUS;
    const xf_t t = { x, y, cosf(rot), sinf(rot) };

    // A chubby white rooster: red comb + wattle, brown tail fan.
    // tail feathers fanned up behind the body: black outline, then brown on top
    static const float tail[3][2] = { { -R - 4, -12 }, { -R - 7, -6 }, { -R - 6, 0 } };
    for (int k = 0; k < 3; k++)
        gfx_capsule(wx(&t, -R + 4, -1), wy(&t, -R + 4, -1), wx(&t, tail[k][0], tail[k][1]), wy(&t, tail[k][0], tail[k][1]), 3.0f, OUTLINE);
    for (int k = 0; k < 3; k++)
        gfx_capsule(wx(&t, -R + 4, -1), wy(&t, -R + 4, -1), wx(&t, tail[k][0], tail[k][1]), wy(&t, tail[k][0], tail[k][1]), 1.6f, DARK_ORANGE);   // closest to brown in the 16 colors

    // comb (three bumps on top) + body outline
    ldisc(&t, -3, -R,     3.6f, OUTLINE);
    ldisc(&t,  1, -R - 3, 4.2f, OUTLINE);
    ldisc(&t,  5, -R - 1, 3.6f, OUTLINE);
    gfx_disc(x, y, R + 2, OUTLINE);
    ldisc(&t, -3, -R,     2.4f, RED);
    ldisc(&t,  1, -R - 3, 3.0f, RED);
    ldisc(&t,  5, -R - 1, 2.4f, RED);

    // body: pinkish shade on the lower right, white lit from the upper left
    gfx_disc(x, y, R, LIGHT_PINK);
    gfx_disc(x - 1.2f, y - 1.5f, R - 1.8f, WHITE);

    // rosy cheek
    ldisc(&t, 5, 3, 2.2f, PINK);

    // eye: one shiny black dot (side view)
    if (face == BIRD_BLINK) {                          // happy closed eye:  ^
        lline(&t, 2, -2, 4, -4, OUTLINE);  lline(&t, 4, -4, 6, -2, OUTLINE);
    } else if (face == BIRD_OUCH) {                    // squeezed shut:  >
        lline(&t, 2, -5, 6, -3, OUTLINE);  lline(&t, 6, -3, 2, -1, OUTLINE);
    } else {
        float look = face == BIRD_FLYING ? 1.0f : 0.0f;     // eye forward in flight
        ldisc(&t, 4 + look, -3, 2.8f, OUTLINE);
        gfx_px(gfx_round(wx(&t, 3 + look, -4)), gfx_round(wy(&t, 3 + look, -4)), WHITE);
    }

    // wattle hanging under the beak
    ldisc(&t, 10, 7, 2.9f, OUTLINE);
    ldisc(&t, 10, 7, 1.8f, RED);

    // beak
    ltri(&t, 9, -2.0f, 9, 6.0f, 17, 2.0f, OUTLINE);
    ltri(&t, 10, -0.6f, 10, 4.6f, 15.5f, 2.0f, YELLOW);
    if (face == BIRD_FLYING) lline(&t, 11, 2.0f, 14, 2.0f, DARK_ORANGE);   // beak open a crack
}

// ---------------------------------------------------------------------
// Slingshot bands + pouch (the wooden frame is part of the background)
// ---------------------------------------------------------------------
#define BAND_COLOR BLACK
#define ARM_R 5

// Returns the pouch-side position of the bird through (*bx, *by).
static void draw_bands(float angle_deg, float power, float kick) {
    const float tip_y = SLING_FORK_Y - SLING_ARM_DY;
    const float lx = SLING_X - SLING_ARM_DX, rx = SLING_X + SLING_ARM_DX;
    float bx, by;
    physics_pouch_position(angle_deg, power, &bx, &by);
    float a = angle_deg * 0.017453293f;
    float ax = cosf(a), ay = -sinf(a);                   // aim direction (screen coords)
    float px = bx - ax * (BIRD_RADIUS - 2) + ax * kick;  // pouch centre
    float py = by - ay * (BIRD_RADIUS - 2) + ay * kick;

    // stretched bands get thinner
    float thick = 2.0f - power * 0.7f;
    gfx_capsule(lx, tip_y + 4, px, py, thick, BAND_COLOR);
    gfx_capsule(rx, tip_y + 4, px, py, thick, BAND_COLOR);
    gfx_capsule(px + ay * 9, py - ax * 9, px - ay * 9, py + ax * 9, 3.0f, BAND_COLOR);
    gfx_capsule(px + ay * 7, py - ax * 7, px - ay * 7, py + ax * 7, 1.2f, DARK_ORANGE);   // leather
}

// ---------------------------------------------------------------------
// Aiming arc + trails
// ---------------------------------------------------------------------
// Would a bird centred at (x, y) be touching this body?
static bool bird_would_hit(const obj_t *o, float x, float y) {
    float dx = x - o->x, dy = y - o->y, reach = o->bound + BIRD_RADIUS;
    if (dx * dx + dy * dy >= reach * reach) return false;
    if (o->shape == SHAPE_CIRCLE) return true;
    // closest point on the (rotated) box
    float lx = dx * o->co + dy * o->si, ly = -dx * o->si + dy * o->co;
    float ex = fabsf(lx) - o->hw, ey = fabsf(ly) - o->hh;
    if (ex < 0.0f) ex = 0.0f;
    if (ey < 0.0f) ey = 0.0f;
    return ex * ex + ey * ey < (float)(BIRD_RADIUS * BIRD_RADIUS);
}

// Dotted preview of the flight, using the same physics as the real flight.
// It stops at the first thing the bird would hit.
static void draw_aim_arc(const world_t *w, float angle_deg, float power) {
    if (power <= 0.0f) return;
    body_t b;
    physics_launch(&b, angle_deg, power);
    int dot = 0;
    for (int step = 0; step < 600; step++) {             // up to 10 s of flight
        physics_step(&b, PHYS_DT);
        if (b.y + BIRD_RADIUS > GROUND_Y || b.x > SCREEN_W || b.x < 0) break;
        if (b.x > SLING_X + 60) {                        // nothing to hit near the slingshot
            bool hit = false;
            for (int i = 0; i < w->count && !hit; i++) {
                if (w->objs[i].alive && w->objs[i].mat != MAT_BIRD) hit = bird_would_hit(&w->objs[i], b.x, b.y);
            }
            if (hit) break;
        }
        if (step % 5 == 4) {
            float r = 3.2f - dot * 0.07f;
            if (r < 1.6f) r = 1.6f;
            gfx_disc(b.x, b.y, r + 1.0f, BLUE);
            gfx_disc(b.x, b.y, r, WHITE);
            dot++;
        }
    }
}

static void draw_trail(const short (*pts)[2], int n) {
    for (int i = 0; i < n; i++) gfx_disc(pts[i][0], pts[i][1], (i & 1) ? 1.6f : 2.6f, WHITE);
}

// ---------------------------------------------------------------------
// On-screen display
// ---------------------------------------------------------------------
static void round_rect(int x0, int y0, int x1, int y1, int r, char c) {
    gfx_rect(x0 + r, y0, x1 - r, y1, c);
    gfx_rect(x0, y0 + r, x1, y1 - r, c);
    gfx_disc(x0 + r, y0 + r, r, c); gfx_disc(x1 - r, y0 + r, r, c);
    gfx_disc(x0 + r, y1 - r, r, c); gfx_disc(x1 - r, y1 - r, r, c);
}

static void star_shape(float cx, float cy, float R, char c) {
    float px[10], py[10];
    for (int i = 0; i < 10; i++) {
        float a = -1.5708f + i * 0.62832f, rad = (i & 1) ? R * 0.42f : R;
        px[i] = cx + cosf(a) * rad; py[i] = cy + sinf(a) * rad;
    }
    for (int i = 0; i < 10; i++) {
        int j = (i + 1) % 10;
        gfx_tri(cx, cy, px[i], py[i], px[j], py[j], c);
    }
}

static void star(float cx, float cy, float R, bool earned) {
    star_shape(cx, cy, R + 3.0f, OUTLINE);
    star_shape(cx, cy, R, earned ? YELLOW : BLUE);
    if (earned) star_shape(cx - R * 0.08f, cy - R * 0.1f, R * 0.45f, WHITE);
}

// Where things sit on screen
#define HUD_BAR_X  200
#define HUD_BAR_Y  451
#define HUD_BAR_W  110
#define HUD_BAR_H  15

// The parts of the display that never change. These are painted into the
// scenery cache once (see Scenery below) instead of being redrawn every frame.
void render_hud_static(void) {
    gfx_text_outlined(14, 10, "SCORE", 1, YELLOW, OUTLINE);
    gfx_text_outlined(14, 50, "ROOSTERS USED", 1, WHITE, OUTLINE);
    gfx_text_outlined(14, 452, "ANGLE", 2, WHITE, OUTLINE);
    gfx_text_outlined(132, 452, "POWER", 2, WHITE, OUTLINE);
    gfx_rect(HUD_BAR_X - 2, HUD_BAR_Y - 2, HUD_BAR_X + HUD_BAR_W + 1, HUD_BAR_Y + HUD_BAR_H + 1, OUTLINE);
    gfx_rect(HUD_BAR_X, HUD_BAR_Y, HUD_BAR_X + HUD_BAR_W - 1, HUD_BAR_Y + HUD_BAR_H - 1, DARK_BLUE);
    gfx_text_outlined(424, 462, "serial:  angle  power  fire  reset", 1, YELLOW, OUTLINE);
}

// Small pig face for the "pigs left" counter.
static void pig_icon(float x, float y) {
    gfx_disc(x - 4.5f, y - 5.5f, 3.2f, OUTLINE);
    gfx_disc(x + 4.5f, y - 5.5f, 3.2f, OUTLINE);
    gfx_disc(x, y, 8.5f, OUTLINE);
    gfx_disc(x - 4.5f, y - 5.5f, 1.8f, GREEN);
    gfx_disc(x + 4.5f, y - 5.5f, 1.8f, GREEN);
    gfx_disc(x, y, 7.0f, GREEN);
    gfx_rect((int)x - 4, (int)y - 3, (int)x - 2, (int)y - 1, WHITE);
    gfx_rect((int)x + 2, (int)y - 3, (int)x + 4, (int)y - 1, WHITE);
    gfx_px((int)x - 3, (int)y - 2, OUTLINE);
    gfx_px((int)x + 3, (int)y - 2, OUTLINE);
    gfx_rect((int)x - 3, (int)y + 1, (int)x + 3, (int)y + 4, OUTLINE);
    gfx_rect((int)x - 2, (int)y + 2, (int)x + 2, (int)y + 3, MED_GREEN);
}

// The numbers that change.
static void draw_hud(const scene_t *s) {
    char buf[24];

    snprintf(buf, sizeof buf, "%d", s->score);
    gfx_text_outlined(14, 22, buf, 3, WHITE, OUTLINE);
    snprintf(buf, sizeof buf, "%d", s->shots);
    gfx_text_outlined(14 + gfx_text_width("ROOSTERS USED ", 1), 50, buf, 1, WHITE, OUTLINE);   // right after the label

    for (int i = 0; i < s->pigs_left && i < 10; i++) pig_icon((float)(SCREEN_W - 20 - i * 22), 22.0f);

    snprintf(buf, sizeof buf, "%d", (int)(s->aim_angle + 0.5f));
    gfx_text_outlined(86, 452, buf, 2, WHITE, OUTLINE);

    // power bar: green -> yellow -> red
    int fill = (int)(s->aim_power * HUD_BAR_W);
    int g = HUD_BAR_W * 5 / 10, y2 = HUD_BAR_W * 8 / 10;
    int y0 = HUD_BAR_Y, y1 = HUD_BAR_Y + HUD_BAR_H - 1;
    if (fill > 0)  gfx_rect(HUD_BAR_X, y0, HUD_BAR_X + (fill < g ? fill : g) - 1, y1, GREEN);
    if (fill > g)  gfx_rect(HUD_BAR_X + g, y0, HUD_BAR_X + (fill < y2 ? fill : y2) - 1, y1, YELLOW);
    if (fill > y2) gfx_rect(HUD_BAR_X + y2, y0, HUD_BAR_X + fill - 1, y1, RED);
    if (fill > 0)  gfx_hspan(HUD_BAR_X, HUD_BAR_X + fill - 1, y0 + 2, WHITE);          // glossy stripe
    for (int k = 1; k < 4; k++) gfx_rect(HUD_BAR_X + HUD_BAR_W * k / 4, y0, HUD_BAR_X + HUD_BAR_W * k / 4, y1, OUTLINE);
    snprintf(buf, sizeof buf, "%d%%", (int)(s->aim_power * 100.0f + 0.5f));
    gfx_text_outlined(HUD_BAR_X + HUD_BAR_W + 8, 452, buf, 2, WHITE, OUTLINE);
}

static void draw_level_clear(const scene_t *s) {
    if (s->clear_frames < 50) return;           // let the last pop play out first

    // plain panel, no animation
    const int w = 340, h = 172, x0 = (SCREEN_W - w) / 2, y0 = 110;
    int x1 = x0 + w - 1, y1 = y0 + h - 1;

    round_rect(x0 - 3, y0 - 3, x1 + 3, y1 + 3, 14, OUTLINE);
    round_rect(x0, y0, x1, y1, 12, WHITE);
    round_rect(x0 + 4, y0 + 4, x1 - 4, y1 - 4, 9, DARK_BLUE);

    const char *title = "LEVEL CLEAR!";
    gfx_text_outlined(SCREEN_W / 2 - gfx_text_width(title, 4) / 2, y0 + 16, title, 4, YELLOW, OUTLINE);

    for (int i = 0; i < 3; i++)
        star((float)(SCREEN_W / 2 + (i - 1) * 62), (float)(y0 + 86 - (i == 1 ? 6 : 0)), 20.0f, i < s->stars);

    char buf[48];
    snprintf(buf, sizeof buf, "SCORE %d", s->score);
    gfx_text_outlined(SCREEN_W / 2 - gfx_text_width(buf, 2) / 2, y0 + 122, buf, 2, WHITE, OUTLINE);
    snprintf(buf, sizeof buf, "ROOSTERS USED %d", s->shots);
    gfx_text_outlined(SCREEN_W / 2 - gfx_text_width(buf, 1) / 2, y0 + 146, buf, 1, CYAN, OUTLINE);
}

// ---------------------------------------------------------------------
// Frame
// ---------------------------------------------------------------------
void render_init(void) {
    render_background_build();
}

void render_scene(const scene_t *s, char *framebuffer) {
    const world_t *w = s->world;
    gfx_target(framebuffer);

    render_background_blit();       // scenery

    const obj_t *bird = (s->bird_idx >= 0 && w->objs[s->bird_idx].alive) ? &w->objs[s->bird_idx] : 0;

    // blocks first, then pigs on top
    for (int i = 0; i < w->count; i++) {
        const obj_t *o = &w->objs[i];
        if (o->alive && o->shape == SHAPE_BOX) draw_block(o, i);
    }
    for (int i = 0; i < w->count; i++) {
        const obj_t *o = &w->objs[i];
        if (!o->alive || o->mat != MAT_PIG) continue;
        mood_t m = {0};
        if (bird) { m.has_target = true; m.look_x = bird->x; m.look_y = bird->y; }
        m.blink = ((s->frame + (unsigned)i * 53u) % 190u) < 7u;
        draw_pig(o, &m);
    }

    // slingshot + bird
    if (s->aiming) {
        float bx, by;
        physics_pouch_position(s->aim_angle, s->aim_power, &bx, &by);
        draw_aim_arc(w, s->aim_angle, s->aim_power);
        draw_bands(s->aim_angle, s->aim_power, 0.0f);
        draw_bird(bx, by, 0.0f, (s->frame % 210u) < 8u ? BIRD_BLINK : BIRD_IDLE);
    } else {
        draw_trail(s->trail, s->trail_count);
        draw_bands(s->aim_angle, 0.0f, s->band_kick);
        if (bird) draw_bird(bird->x, bird->y, bird->angle, bird->touched ? BIRD_OUCH : BIRD_FLYING);
    }

    fx_draw();

    draw_hud(s);
    if (s->clear_frames >= 0) draw_level_clear(s);
}

// =====================================================================
// Scenery
// =====================================================================
// The static scenery (sky, sun, clouds, mountains, hills, ground
// and the wooden slingshot frame).
//
// It never changes, so it is painted once into an off-screen copy and then
// block-copied to the screen every frame. That makes it nearly free per frame,
// which is why it can afford per-pixel shading.

static char bg_cache[GFX_BUF_BYTES];


// ---------------------------------------------------------------------
// Sky
// ---------------------------------------------------------------------
static void sky(void) {
    // deep blue overhead, fading to a pale haze at the horizon
    for (int y = 0; y < GROUND_Y; y++) {
        if (y < 210) gfx_hspan_mix(0, GFX_W - 1, y, BLUE, LIGHT_BLUE, 2 + y * 14 / 210);
        else         gfx_hspan_mix(0, GFX_W - 1, y, LIGHT_BLUE, WHITE, (y - 210) * 9 / (GROUND_Y - 210));
    }
}

static void sun(float cx, float cy) {
    // soft glow, then the disc
    for (int y = (int)cy - 52; y <= (int)cy + 52; y++) {
        for (int x = (int)cx - 52; x <= (int)cx + 52; x++) {
            float d = sqrtf((x - cx) * (x - cx) + (y - cy) * (y - cy));
            if (d < 50.0f) gfx_px_blend(x, y, d < 34.0f ? YELLOW : WHITE, (int)(11.0f * (1.0f - d / 50.0f)));
        }
    }
    gfx_disc(cx, cy, 21, ORANGE);
    gfx_disc(cx, cy, 19, YELLOW);
    gfx_disc_blend(cx - 5, cy - 6, 9, WHITE, 9);
}

// A soft blob lit from above: `top` color fading into `bottom` color.
static void lit_blob(float cx, float cy, float rx, float ry, char top, char bottom, int max_level) {
    for (int y = (int)ceilf(cy - ry); y <= (int)floorf(cy + ry); y++) {
        float t = (y - cy) / ry;                       // -1 top .. +1 bottom
        float half = rx * sqrtf(1.0f - t * t);
        int level = (int)((t + 0.15f) * max_level);    // shading starts just above the middle
        gfx_hspan_mix(gfx_round(cx - half), gfx_round(cx + half), y, top, bottom, level < 0 ? 0 : level);
    }
}

static void cloud(float x, float y, float s) {
    lit_blob(x - 22 * s, y + 2 * s, 16 * s, 10 * s, WHITE, LIGHT_BLUE, 8);
    lit_blob(x + 24 * s, y + 3 * s, 15 * s,  9 * s, WHITE, LIGHT_BLUE, 8);
    lit_blob(x - 6 * s,  y - 7 * s, 17 * s, 14 * s, WHITE, LIGHT_BLUE, 6);
    lit_blob(x + 10 * s, y - 3 * s, 14 * s, 12 * s, WHITE, LIGHT_BLUE, 6);
    lit_blob(x,          y + 5 * s, 30 * s,  8 * s, WHITE, LIGHT_BLUE, 9);
}

// ---------------------------------------------------------------------
// Land
// ---------------------------------------------------------------------

// Hazy far-off mountain ridge.
static void mountains(void) {
    for (int x = 0; x < GFX_W; x++) {
        float h = 78.0f + 26.0f * sinf(x * 0.0125f + 0.6f) + 15.0f * sinf(x * 0.031f + 2.1f)
                + 7.0f * sinf(x * 0.071f + 4.0f);
        int top = GROUND_Y - (int)h;
        for (int y = top; y < GROUND_Y; y++) {
            int depth = y - top;
            if (depth < 2)       gfx_px_mix(x, y, LIGHT_BLUE, WHITE, 6);          // lit rim
            else                 gfx_px_mix(x, y, LIGHT_BLUE, BLUE, 5 + (depth > 40 ? 0 : (40 - depth) / 8));
        }
    }
}

// Rounded grassy hill sitting on the ground line, lit from the upper left.
static void hill(float cx, float rx, float ry, char dark, char mid, char light) {
    for (int y = GROUND_Y - (int)ry; y < GROUND_Y; y++) {
        float ny = (y - GROUND_Y) / ry;                 // -1 top .. 0 base
        float half = rx * sqrtf(1.0f - ny * ny);
        for (int x = (int)(cx - half); x <= (int)(cx + half); x++) {
            float nx = (x - cx) / rx;
            float light_amt = -0.55f * nx - 0.85f * ny - 0.15f;   // facing up-left = bright
            int k = (int)(light_amt * 24.0f);
            if (k >= 8)      gfx_px_mix(x, y, mid, light, k - 8 > 12 ? 12 : k - 8);
            else if (k >= 0) gfx_px(x, y, mid);
            else             gfx_px_mix(x, y, mid, dark, -k > 14 ? 14 : -k);
        }
    }
}

static void bush(float cx, float base_y, float r) {
    hill(cx - r * 0.7f, r * 0.8f, r * 0.8f, DARK_GREEN, DARK_GREEN, MED_GREEN);
    hill(cx + r * 0.7f, r * 0.8f, r * 0.75f, DARK_GREEN, DARK_GREEN, MED_GREEN);
    hill(cx, r, r * 1.15f, DARK_GREEN, DARK_GREEN, MED_GREEN);
    (void)base_y;
}

#define GRASS_H 15   // depth of the grass strip below GROUND_Y

static void ground(void) {
    // dirt: brown (orange + black dither), darker with depth, with wavy layers
    for (int y = GROUND_Y; y < GFX_H_PX; y++) {
        for (int x = 0; x < GFX_W; x++) {
            int depth = y - GROUND_Y;
            float wave = 3.0f * sinf(x * 0.021f + depth * 0.05f) + 2.0f * sinf(x * 0.057f);
            int band = ((int)(depth + wave) / 11) & 1;
            int level = 5 + depth / 9 + band * 2;
            if ((hash((unsigned)(x * 7919 + y * 104729)) & 31) == 0) level += 4;   // grit
            gfx_px_mix(x, y, DARK_ORANGE, BLACK, level > 13 ? 13 : level);
        }
    }
    // pebbles
    for (unsigned i = 0; i < 26; i++) {
        unsigned h = hash(i + 91);
        float x = (float)(h % GFX_W), y = (float)(GROUND_Y + GRASS_H + 6 + (h >> 10) % 34);
        float rx = 2.5f + (float)((h >> 20) % 4), ry = rx * 0.6f;
        gfx_ellipse(x, y + 1, rx + 1, ry + 1, BLACK);
        gfx_ellipse(x, y, rx, ry, (h >> 24) & 1 ? ORANGE : DARK_ORANGE);
    }

    // grass strip: bright on top, darker lower down, ragged bottom edge
    for (int x = 0; x < GFX_W; x++) {
        int ragged = (int)(hash((unsigned)x / 3 + 500) % 5);
        int bottom = GROUND_Y + GRASS_H - 3 + ragged;
        for (int y = GROUND_Y; y <= bottom; y++) {
            int depth = y - GROUND_Y;
            if (y >= bottom - 1)   gfx_px(x, y, DARK_GREEN);
            else if (depth < 4)    gfx_px_mix(x, y, GREEN, MED_GREEN, depth * 2);
            else                   gfx_px_mix(x, y, MED_GREEN, DARK_GREEN, (depth - 4) * 16 / GRASS_H);
        }
        gfx_px_blend(x, bottom + 1, BLACK, 10);    // shadow under the turf
        gfx_px_blend(x, bottom + 2, BLACK, 5);
    }
    // blades sticking up behind the play field
    for (int x = 0; x < GFX_W; x++) {
        int h = render_grass_blade(x) + 2;
        for (int k = 1; k <= h; k++) gfx_px(x, GROUND_Y - k, ((x >> 1) & 1) ? GREEN : MED_GREEN);
    }
}

int render_grass_blade(int x) {
    unsigned h = hash((unsigned)(x / 2) + 77);
    return (h % 7 == 0) ? 4 : (int)(h % 3);
}

// ---------------------------------------------------------------------
// Slingshot frame (the bands and pouch move, so they are drawn each frame)
// ---------------------------------------------------------------------
#define WOOD_COLOR  DARK_ORANGE
#define WOOD_SHINE  ORANGE
#define TRUNK_R 7

static void arm(float side, float r, char c) {   // side = -1 left, +1 right
    const float ex = SLING_X + side * (SLING_ARM_DX - 3), ey = SLING_FORK_Y - 14;
    const float tx = SLING_X + side * SLING_ARM_DX,       ty = SLING_FORK_Y - SLING_ARM_DY;
    gfx_capsule(SLING_X, SLING_FORK_Y + 2, ex, ey, r, c);
    gfx_capsule(ex, ey, tx, ty, r, c);
}

static void knob(float side, float r, char c) {
    gfx_disc(SLING_X + side * SLING_ARM_DX, SLING_FORK_Y - SLING_ARM_DY - 1, r, c);
}

static void grass_tuft(float x, float h, float lean) {
    const float y = GROUND_Y + 4;
    gfx_tri(x - 3.0f, y, x + 3.0f, y, x + lean, y - h, OUTLINE);
    gfx_tri(x - 1.8f, y, x + 1.8f, y, x + lean, y - h + 2, GREEN);
}

static void slingshot_frame(void) {
    const float X = SLING_X, F = SLING_FORK_Y;
    const float base_y = GROUND_Y + 4;
    const float tip_y  = F - SLING_ARM_DY;
    const float lx = X - SLING_ARM_DX, rx = X + SLING_ARM_DX;

    // soft shadow on the grass
    for (int y = GROUND_Y + 2; y <= GROUND_Y + 9; y++) {
        float t = (y - (GROUND_Y + 5.5f)) / 4.0f;
        float half = 26.0f * sqrtf(1.0f - t * t);
        gfx_hspan_blend((int)(X + 6 - half), (int)(X + 6 + half), y, DARK_GREEN, 9);
    }

    // all outlines first, then all fills, so the joints are seamless
    gfx_capsule(X, base_y, X, F, TRUNK_R + 2, OUTLINE);
    arm(-1, ARM_R + 2, OUTLINE);
    arm(+1, ARM_R + 2, OUTLINE);
    knob(-1, ARM_R + 3, OUTLINE);
    knob(+1, ARM_R + 3, OUTLINE);

    gfx_capsule(X, base_y, X, F, TRUNK_R, WOOD_COLOR);
    arm(-1, ARM_R, WOOD_COLOR);
    arm(+1, ARM_R, WOOD_COLOR);
    knob(-1, ARM_R + 1, WOOD_COLOR);
    knob(+1, ARM_R + 1, WOOD_COLOR);

    // shaded right side (orange + black dither = brown), shiny left side
    for (int y = (int)F - 2; y <= (int)base_y - 2; y++) gfx_hspan_blend((int)X + 3, (int)X + 6, y, BLACK, 6);
    gfx_capsule(X - 3.5f, base_y - 6, X - 3.5f, F - 2, 1.5f, WOOD_SHINE);
    for (int s = -1; s <= 1; s += 2) {
        float ex = X + s * (SLING_ARM_DX - 3) - 2.5f, ey = F - 14;
        gfx_capsule(ex, ey, X + s * SLING_ARM_DX - 2.5f, tip_y, 1.2f, WOOD_SHINE);
        gfx_disc(X + s * SLING_ARM_DX - 2, tip_y - 3, 1.8f, WOOD_SHINE);
    }

    // wood knot
    gfx_ellipse(X + 2, base_y - 22, 2.5f, 3.5f, OUTLINE);
    gfx_ellipse(X + 2, base_y - 22, 1.2f, 2.0f, WOOD_SHINE);

    // rope wrapped around the fork
    for (int i = 0; i < 3; i++) {
        float y = F + 4 + i * 5;
        gfx_capsule(X - TRUNK_R - 1, y + 2, X + TRUNK_R + 1, y - 2, 2.6f, OUTLINE);
    }
    for (int i = 0; i < 3; i++) {
        float y = F + 4 + i * 5;
        gfx_capsule(X - TRUNK_R, y + 2, X + TRUNK_R, y - 2, 1.4f, YELLOW);
    }

    // band ties under each knob
    gfx_capsule(lx - ARM_R - 1, tip_y + 4, lx + ARM_R + 1, tip_y + 4, 1.6f, OUTLINE);
    gfx_capsule(rx - ARM_R - 1, tip_y + 4, rx + ARM_R + 1, tip_y + 4, 1.6f, OUTLINE);

    grass_tuft(X - 14, 9, -2);
    grass_tuft(X - 10, 13, -1);
    grass_tuft(X + 10, 13, 1);
    grass_tuft(X + 14, 9, 2);
}

// ---------------------------------------------------------------------
// Build + blit
// ---------------------------------------------------------------------
void render_background_build(void) {
    char *saved = gfx_get_target();
    gfx_target(bg_cache);

    sky();
    sun(338, 62);
    cloud(120, 108, 1.15f);
    cloud(520, 120, 1.25f);
    cloud(255, 170, 0.70f);
    cloud(620, 62, 0.85f);
    cloud(30, 215, 0.60f);

    mountains();

    // back row of hills (darker), then the front row
    hill(330, 150, 62, DARK_GREEN, DARK_GREEN, MED_GREEN);
    hill(610, 170, 74, DARK_GREEN, DARK_GREEN, MED_GREEN);
    hill(40, 130, 50, DARK_GREEN, DARK_GREEN, MED_GREEN);
    hill(190, 175, 44, DARK_GREEN, MED_GREEN, GREEN);
    hill(480, 215, 52, DARK_GREEN, MED_GREEN, GREEN);
    hill(700, 130, 40, DARK_GREEN, MED_GREEN, GREEN);
    bush(262, GROUND_Y, 13);
    bush(22, GROUND_Y, 16);
    bush(632, GROUND_Y, 14);

    ground();
    slingshot_frame();
    render_hud_static();

    gfx_target(saved);
}

void render_background_blit(void) {
    memcpy(gfx_get_target(), bg_cache, GFX_BUF_BYTES);
}

// =====================================================================
// Effects
// =====================================================================
// Particles and score popups: debris, dust, feathers, smoke puffs.
// Visual only -- none of this affects the physics.

typedef enum {
    P_SPLINTER,   // wood: spinning sliver
    P_SHARD,      // ice: spinning triangle
    P_CHUNK,      // stone: spinning little block
    P_PUFF,       // smoke / dust: growing, fading cloud
    P_FEATHER,    // bird feather: flutters down
    P_SPARK,      // impact star: quick flash
    P_BIT,        // round blob (pig bits)
} ptype_t;

typedef struct {
    unsigned char alive, type, color;
    short life, max_life;        // frames left / total
    float x, y, vx, vy;          // px, px/frame
    float angle, spin;           // rad, rad/frame
    float size;
} particle_t;

typedef struct {
    short life;
    short points, scale;
    float x, y;
} popup_t;

#define MAX_PARTICLES 64     // kept small to leave RAM for Wi-Fi
#define MAX_POPUPS    8
#define POPUP_FRAMES  55

static particle_t parts[MAX_PARTICLES];
static popup_t popups[MAX_POPUPS];

// ---------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------
static unsigned rng_state = 0x1234abcdU;
static unsigned rnd(void) {
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}
static float frand(float lo, float hi) {            // uniform in [lo, hi)
    return lo + (hi - lo) * (float)(rnd() & 0xFFFF) * (1.0f / 65536.0f);
}

static particle_t *spawn(ptype_t type, float x, float y, float vx, float vy, int life, float size, char color) {
    for (int i = 0; i < MAX_PARTICLES; i++) {
        particle_t *p = &parts[i];
        if (p->alive) continue;
        p->alive = 1; p->type = (unsigned char)type; p->color = (unsigned char)color;
        p->life = p->max_life = (short)life;
        p->x = x; p->y = y; p->vx = vx; p->vy = vy;
        p->angle = frand(0.0f, 6.28f);
        p->spin = frand(-0.35f, 0.35f);
        p->size = size;
        return p;
    }
    return 0;
}

// One piece of debris in the style of a material.
static void debris(material_t mat, float x, float y, float vx, float vy) {
    switch (mat) {
    case MAT_WOOD:
        spawn(P_SPLINTER, x, y, vx, vy, (int)frand(28, 50), frand(3.0f, 6.5f), (rnd() & 1) ? DARK_ORANGE : ORANGE);
        break;
    case MAT_ICE:
        spawn(P_SHARD, x, y, vx, vy, (int)frand(24, 44), frand(2.5f, 5.0f), (rnd() & 1) ? CYAN : WHITE);
        break;
    case MAT_STONE:
        spawn(P_CHUNK, x, y, vx, vy, (int)frand(30, 52), frand(1.8f, 3.6f), WHITE);
        break;
    case MAT_PIG:
        spawn(P_BIT, x, y, vx, vy, (int)frand(22, 40), frand(1.5f, 3.0f), GREEN);
        break;
    default:
        break;
    }
}

// ---------------------------------------------------------------------
// Spawning
// ---------------------------------------------------------------------
void fx_reset(void) {
    for (int i = 0; i < MAX_PARTICLES; i++) parts[i].alive = 0;
    for (int i = 0; i < MAX_POPUPS; i++) popups[i].life = 0;
}

void fx_popup(float x, float y, int points, int scale) {
    for (int i = 0; i < MAX_POPUPS; i++) {
        if (popups[i].life > 0) continue;
        popups[i].life = POPUP_FRAMES;
        popups[i].points = (short)points;
        popups[i].scale = (short)scale;
        popups[i].x = x; popups[i].y = y;
        return;
    }
}

void fx_on_event(const event_t *e) {
    switch (e->kind) {
    case EV_BLOCK_BREAK: {
        // scatter pieces from all over the block, carrying some of its motion
        float co = cosf(e->angle), si = sinf(e->angle);
        int n = 6 + (int)(e->hw * e->hh / 40.0f);
        if (n > 14) n = 14;
        for (int i = 0; i < n; i++) {
            float lx = frand(-e->hw, e->hw), ly = frand(-e->hh, e->hh);
            float x = e->x + lx * co - ly * si, y = e->y + lx * si + ly * co;
            debris(e->mat, x, y,
                   e->vx / 120.0f + frand(-2.2f, 2.2f), e->vy / 120.0f + frand(-3.2f, 0.8f));
        }
        spawn(P_PUFF, e->x, e->y, 0, -0.2f, 16, 5.0f, WHITE);
        break;
    }
    case EV_PIG_POP: {
        for (int i = 0; i < 8; i++) {                 // ring of smoke
            float a = i * 0.785f + frand(-0.2f, 0.2f);
            spawn(P_PUFF, e->x + cosf(a) * e->hw * 0.4f, e->y + sinf(a) * e->hw * 0.4f,
                  cosf(a) * 1.3f, sinf(a) * 1.3f - 0.2f, (int)frand(18, 26), 4.0f, WHITE);
        }
        for (int i = 0; i < 7; i++) debris(MAT_PIG, e->x, e->y, frand(-2.5f, 2.5f), frand(-3.5f, 0.5f));
        for (int i = 0; i < 4; i++) spawn(P_SPARK, e->x + frand(-8, 8), e->y + frand(-8, 8), 0, 0, 10, 5.0f, YELLOW);
        break;
    }
    case EV_HIT: {
        int n = (int)(e->strength / 7.0f);
        if (n > 4) n = 4;
        material_t chip = e->mat;
        if (chip == MAT_BIRD || chip == MAT_GROUND || chip == MAT_PIG) chip = e->other;
        for (int i = 0; i < n; i++) {
            debris(chip, e->x, e->y, e->vx / 160.0f + frand(-1.6f, 1.6f), e->vy / 160.0f + frand(-2.4f, 0.4f));
        }
        if (e->mat == MAT_BIRD || e->other == MAT_BIRD) {
            spawn(P_SPARK, e->x, e->y, 0, 0, 8, 6.0f, WHITE);
            int feathers = e->strength > 12.0f ? 3 : 1;
            for (int i = 0; i < feathers; i++) {
                spawn(P_FEATHER, e->x, e->y, frand(-1.5f, 1.5f), frand(-2.0f, -0.4f), (int)frand(45, 70), 3.5f, RED);
            }
        }
        if (e->mat == MAT_GROUND || e->other == MAT_GROUND) {
            for (int i = 0; i < 2; i++) {
                spawn(P_PUFF, e->x + frand(-6, 6), GROUND_Y - 2, frand(-0.8f, 0.8f), frand(-0.6f, -0.1f), 18, 3.0f, WHITE);
            }
        }
        break;
    }
    }
}

void fx_bird_poof(float x, float y) {
    for (int i = 0; i < 6; i++) {
        float a = i * 1.047f;
        spawn(P_PUFF, x, y, cosf(a) * 1.0f, sinf(a) * 1.0f - 0.2f, 18, 4.0f, WHITE);
    }
    for (int i = 0; i < 6; i++) {
        spawn(P_FEATHER, x, y, frand(-2.0f, 2.0f), frand(-2.6f, -0.6f), (int)frand(50, 80), 3.5f, RED);
    }
}

// ---------------------------------------------------------------------
// Update
// ---------------------------------------------------------------------
void fx_update(void) {
    for (int i = 0; i < MAX_PARTICLES; i++) {
        particle_t *p = &parts[i];
        if (!p->alive) continue;
        if (--p->life <= 0) { p->alive = 0; continue; }

        switch (p->type) {
        case P_PUFF:
            p->vx *= 0.92f; p->vy *= 0.92f;
            p->size += 0.28f;
            break;
        case P_SPARK:
            break;
        case P_FEATHER:
            p->vy += 0.035f;                                  // very light
            p->vx = p->vx * 0.95f + 0.25f * sinf(p->life * 0.25f);   // side-to-side flutter
            if (p->vy > 0.9f) p->vy = 0.9f;
            p->angle += 0.12f * sinf(p->life * 0.2f);
            break;
        default:                                              // solid debris
            p->vy += 0.16f;
            p->angle += p->spin;
            if (p->y > GROUND_Y - 1 && p->vy > 0.0f) {        // bounce off the ground, then slide
                p->y = GROUND_Y - 1;
                p->vy = -p->vy * 0.35f;
                p->vx *= 0.6f;
                p->spin *= 0.5f;
            }
            break;
        }
        p->x += p->vx;
        p->y += p->vy;
        if (p->x < -20 || p->x > GFX_W + 20 || p->y > GFX_H_PX + 20) p->alive = 0;
    }

    for (int i = 0; i < MAX_POPUPS; i++) {
        if (popups[i].life > 0) {
            popups[i].life--;
            popups[i].y -= popups[i].life > POPUP_FRAMES - 12 ? 1.6f : 0.35f;   // jump up, then drift
        }
    }
}

// ---------------------------------------------------------------------
// Draw
// ---------------------------------------------------------------------
static void outline_poly(const float (*q)[2], int n) {
    for (int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        gfx_line(gfx_round(q[i][0]), gfx_round(q[i][1]), gfx_round(q[j][0]), gfx_round(q[j][1]), BLACK);
    }
}

void fx_draw(void) {
    for (int i = 0; i < MAX_PARTICLES; i++) {
        const particle_t *p = &parts[i];
        if (!p->alive) continue;
        float co = cosf(p->angle), si = sinf(p->angle), s = p->size;
        float left = (float)p->life / (float)p->max_life;    // 1 = fresh, 0 = gone

        switch (p->type) {
        case P_SPLINTER: {
            float dx = co * s, dy = si * s;
            gfx_capsule(p->x - dx, p->y - dy, p->x + dx, p->y + dy, 2.0f, BLACK);
            gfx_capsule(p->x - dx, p->y - dy, p->x + dx, p->y + dy, 1.0f, (char)p->color);
            break;
        }
        case P_SHARD: {
            const float q[3][2] = {
                {p->x + co * s * 1.4f, p->y + si * s * 1.4f},
                {p->x - co * s - si * s * 0.7f, p->y - si * s + co * s * 0.7f},
                {p->x - co * s + si * s * 0.7f, p->y - si * s - co * s * 0.7f},
            };
            gfx_tri(q[0][0], q[0][1], q[1][0], q[1][1], q[2][0], q[2][1], (char)p->color);
            outline_poly(q, 3);
            break;
        }
        case P_CHUNK: {
            const float q[4][2] = {
                {p->x + (co - si) * s, p->y + (si + co) * s}, {p->x + (-co - si) * s, p->y + (-si + co) * s},
                {p->x + (-co + si) * s, p->y + (-si - co) * s}, {p->x + (co + si) * s, p->y + (si - co) * s},
            };
            gfx_quad_mix(q, WHITE, BLACK, 7);
            outline_poly(q, 4);
            break;
        }
        case P_PUFF:
            gfx_disc_blend(p->x, p->y, s, (char)p->color, (int)(14.0f * left));
            break;
        case P_FEATHER:
            gfx_ellipse_rot(p->x, p->y, s + 1.0f, s * 0.45f + 1.0f, co, si, BLACK);
            gfx_ellipse_rot(p->x, p->y, s, s * 0.45f, co, si, (char)p->color);
            break;
        case P_SPARK: {
            float r = s * (1.3f - left) + 2.0f;               // grows as it fades
            for (int k = 0; k < 4; k++) {
                float a = k * 0.785f + 0.39f;
                gfx_line((int)(p->x - cosf(a) * r), (int)(p->y - sinf(a) * r),
                         (int)(p->x + cosf(a) * r), (int)(p->y + sinf(a) * r), (char)p->color);
            }
            break;
        }
        case P_BIT:
            gfx_disc(p->x, p->y, s + 1.0f, BLACK);
            gfx_disc(p->x, p->y, s, (char)p->color);
            break;
        }
    }

    for (int i = 0; i < MAX_POPUPS; i++) {
        const popup_t *u = &popups[i];
        if (u->life <= 0) continue;
        if (u->life < 10 && (u->life & 1)) continue;          // blink out at the end
        char text[12];
        snprintf(text, sizeof text, "%d", u->points);
        int w = gfx_text_width(text, u->scale);
        gfx_text_outlined((int)u->x - w / 2, (int)u->y, text, u->scale, u->scale > 1 ? YELLOW : WHITE, BLACK);
    }
}
////////// END AI-GENERATED CODE //////////
