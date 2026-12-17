////////// BEGIN AI-GENERATED CODE //////////
// game.c -- the game rules: aiming, firing, scoring, and clearing the level.
// No hardware code here, it just asks audio.c and wifi.c for sounds and buzzes.
#include "game.h"
#include "physics.h"
#include "render.h"
#include "audio.h"   // sfx_play() only -- no hardware calls in here
#include "wifi.h"    // haptic_event() only: buzz the wireless slingshot

#include <math.h>
#include <string.h>

typedef enum {
    STATE_AIMING,   // bird in the pouch, arc follows angle/power
    STATE_FLYING,   // bird launched
    STATE_DONE,     // shot is over; short pause, then reload
} game_state_t;

#define DONE_PAUSE_FRAMES 75    // pause before the next bird appears
#define BIRD_STILL_FRAMES 45    // bird this still for this long = shot is over
#define BIRD_STILL_SPEED  8.0f  // px/s
#define BIRD_MAX_FRAMES   600   // give up on a shot after 10 s no matter what
#define TRAIL_MAX         90
#define TRAIL_EVERY       3     // record a trail dot every N frames

#define POINTS_PIG    5000
#define POINTS_WOOD    500
#define POINTS_ICE     300
#define POINTS_STONE   800

// Stars on the level-clear banner, by number of birds used
#define STARS_3_MAX_SHOTS 4
#define STARS_2_MAX_SHOTS 6

static world_t world;           // the live world (the physics core owns it during a step)
static world_t view;            // copy of the world that the renderer draws from

static game_state_t state;
static slingshot_input_t input; // latest input, kept for drawing
static unsigned frame;          // frames since power-on
static int   state_frames;      // frames spent in the current state
static int   bird_idx;          // index of the bird in world.objs, -1 if none
static int   bird_still;        // frames the bird has been (nearly) motionless
static bool  bird_hit;          // the bird has hit something on this shot (for the buzz)
static float fired_power;       // power of the current shot (for the band recoil)
static short trail[TRAIL_MAX][2];
static int   trail_count;
static int   score, shots;
static int   clear_frames;      // frames since the last pig popped, -1 while pigs remain
static int   stars;

// =====================================================================
// Levels
// =====================================================================
// Pieces are placed by LEFT edge and BOTTOM edge (in screen pixels), which makes
// stacking easy: a piece sitting on another uses the lower piece's top as its
// bottom. GROUND_Y is the top of the grass (420). Screen is 640 x 480.
//
//   BOX(material, left, bottom, width, height)
//   PIG(centre_x, bottom, radius)

typedef struct {
    bool       is_pig;
    material_t mat;
    float      left, bottom, w, h;   // box
    float      cx, r;                // pig (uses bottom too)
} piece_t;

#define BOX(m, l, b, w_, h_) { false, (m), (l), (b), (w_), (h_), 0, 0 }
#define PIG(x, b, r_)        { true,  MAT_PIG, 0, (b), 0, 0, (x), (r_) }

// ---------------------------------------------------------------------
// Level 1 -- a wooden lookout plus a three-storey fort
//
//                                 [ice]            <- 220
//                            [==stone cap==]       <- 240
//                             |   (BOSS)  |        <- top tower, 250-290
//                   [=====wood=====][=====wood=====]  <- 290
//                    ice   (pig)   ice   (pig)   ice    <- floor 2, 300-350
//                   [=====wood=====][=====wood=====]  <- 350
//   lookout          stone (pig)  stone  (pig)  stone  <- floor 1, 360-420
//  [=(pig)=]
//   |     |
// ---------------------------------------------------------------- 420 ground
//  335-385          415 ........................... 605
// ---------------------------------------------------------------------
static const piece_t LEVEL_1[] = {
    // --- wooden lookout out front ---
    BOX(MAT_WOOD,  340, 420, 10, 40),   // left leg
    BOX(MAT_WOOD,  370, 420, 10, 40),   // right leg
    BOX(MAT_WOOD,  335, 380, 50,  8),   // platform      (top at 372)
    PIG(360, 372, 9),                   // lookout pig

    // --- fort, floor 1: stone pillars ---
    BOX(MAT_STONE, 420, 420, 12, 60),   // left pillar   (top at 360)
    BOX(MAT_STONE, 504, 420, 12, 60),   // middle pillar
    BOX(MAT_STONE, 588, 420, 12, 60),   // right pillar
    PIG(468, 420, 11),                  // ground floor pigs
    PIG(552, 420, 12),
    BOX(MAT_WOOD,  415, 360, 95, 10),   // floor planks  (top at 350)
    BOX(MAT_WOOD,  510, 360, 95, 10),

    // --- fort, floor 2: ice pillars ---
    BOX(MAT_ICE,   430, 350, 10, 50),   // left pillar   (top at 300)
    BOX(MAT_ICE,   505, 350, 10, 50),   // middle pillar (holds up both planks)
    BOX(MAT_ICE,   580, 350, 10, 50),   // right pillar
    PIG(472, 350, 10),                  // second floor pigs
    PIG(548, 350, 10),
    BOX(MAT_WOOD,  425, 300, 85, 10),   // roof planks   (top at 290)
    BOX(MAT_WOOD,  510, 300, 85, 10),

    // --- fort, top tower ---
    BOX(MAT_WOOD,  480, 290, 10, 40),   // tower walls   (top at 250)
    BOX(MAT_WOOD,  530, 290, 10, 40),
    PIG(510, 290, 13),                  // boss pig
    BOX(MAT_STONE, 475, 250, 70, 10),   // stone cap     (top at 240)
    BOX(MAT_ICE,   500, 240, 20, 20),   // ice block on top
};

static void build(world_t *w, const piece_t *pieces, int n) {
    for (int i = 0; i < n; i++) {
        const piece_t *p = &pieces[i];
        if (p->is_pig) {
            world_add_pig(w, p->cx, p->bottom - p->r, p->r);
        } else {
            world_add_box(w, p->mat, p->left + p->w * 0.5f, p->bottom - p->h * 0.5f, p->w, p->h);
        }
    }
}

static void level_load(world_t *w, int n) {
    (void)n;  // only one level so far
    world_init(w);
    build(w, LEVEL_1, (int)(sizeof LEVEL_1 / sizeof LEVEL_1[0]));
}

// =====================================================================
// Game state
// =====================================================================
static void set_state(game_state_t s) {
    state = s;
    state_frames = 0;
}

static obj_t *the_bird(void) {
    if (bird_idx < 0) return 0;
    obj_t *b = &world.objs[bird_idx];
    return b->alive ? b : 0;
}

static void reset_level(void) {
    level_load(&world, 1);
    fx_reset();
    bird_idx = -1;
    trail_count = 0;
    score = shots = 0;
    clear_frames = -1;
    stars = 0;
    set_state(STATE_AIMING);
}

void game_init(void) {
    frame = 0;
    memset(&input, 0, sizeof input);
    reset_level();
    view = world;
}

// Impact sounds: at most one every HIT_SFX_GAP frames, so a pile settling
// doesn't turn into a drum roll.
#define HIT_SFX_GAP 4
static unsigned last_hit_sfx_frame;

// Turn what the physics reported into effects, sounds and points.
static void handle_events(void) {
    // A collapse can report many events in one frame; play at most one
    // sound of each kind per frame.
    bool pig_popped = false;
    bool broke[MAT_COUNT] = {0};
    float hardest_hit = 0.0f;

    for (int i = 0; i < world.event_count; i++) {
        const event_t *e = &world.events[i];
        fx_on_event(e);
        if (e->kind == EV_PIG_POP) {
            score += POINTS_PIG;
            fx_popup(e->x, e->y - 14, POINTS_PIG, 2);
            pig_popped = true;
        } else if (e->kind == EV_BLOCK_BREAK) {
            int pts = e->mat == MAT_STONE ? POINTS_STONE : e->mat == MAT_ICE ? POINTS_ICE : POINTS_WOOD;
            score += pts;
            fx_popup(e->x, e->y - 8, pts, 1);
            broke[e->mat] = true;
        } else if (e->kind == EV_HIT && e->strength > hardest_hit) {
            hardest_hit = e->strength;
        }
    }
    world_clear_events(&world);

    if (pig_popped)     { sfx_play(SFX_PIG_EXPLODE, 100); haptic_event(VIBE_PIG); }
    if (broke[MAT_WOOD])  sfx_play(SFX_BREAK_WOOD, 85);
    if (broke[MAT_ICE])   sfx_play(SFX_BREAK_ICE, 85);
    if (broke[MAT_STONE]) sfx_play(SFX_BREAK_STONE, 90);

    // Thud only if nothing broke this frame (the break sound already covers it).
    bool anything_broke = pig_popped || broke[MAT_WOOD] || broke[MAT_ICE] || broke[MAT_STONE];
    if (hardest_hit > 0.0f && !anything_broke && frame - last_hit_sfx_frame >= HIT_SFX_GAP) {
        // strength starts at 4 (weakest reported hit); ~40 and up is full volume
        int vol = 30 + (int)((hardest_hit - 4.0f) * 2.0f);
        sfx_play(SFX_HIT, vol > 100 ? 100 : vol);
        last_hit_sfx_frame = frame;
    }
}

void game_begin_frame(const slingshot_input_t *in) {
    input = *in;
    frame++;

    if (in->reset) {
        reset_level();
        view = world;
        return;
    }

    state_frames++;
    handle_events();
    obj_t *b = the_bird();

    switch (state) {
    case STATE_AIMING:
        if (in->fire) {
            body_t launch;
            physics_launch(&launch, in->angle_deg, in->power);
            bird_idx = world_add_bird(&world, &launch);
            bird_still = 0;
            fired_power = in->power;
            trail_count = 0;
            shots++;
            sfx_play(SFX_THWANG, 80);
            sfx_play(SFX_SCREECH, 90);
            haptic_event(VIBE_LAUNCH);
            bird_hit = false;
            set_state(STATE_FLYING);
        }
        break;

    case STATE_FLYING:
        if (!b) {                              // flew off the side of the screen
            set_state(STATE_DONE);
            break;
        }
        if (b->touched && !bird_hit) {         // first impact: thud in the slingshot
            bird_hit = true;
            haptic_event(VIBE_LAND);
        }
        // trail dots until the bird first hits something
        if (state_frames % TRAIL_EVERY == 0 && trail_count < TRAIL_MAX && !b->touched) {
            trail[trail_count][0] = (short)b->x;
            trail[trail_count][1] = (short)b->y;
            trail_count++;
        }
        if (b->vx * b->vx + b->vy * b->vy < BIRD_STILL_SPEED * BIRD_STILL_SPEED) bird_still++;
        else bird_still = 0;
        if (bird_still >= BIRD_STILL_FRAMES || state_frames >= BIRD_MAX_FRAMES) {
            set_state(STATE_DONE);
        }
        break;

    case STATE_DONE:
        if (state_frames >= DONE_PAUSE_FRAMES) {
            if (b) {                           // bird vanishes in a puff of feathers
                fx_bird_poof(b->x, b->y);
                sfx_play(SFX_POOF, 80);
                b->alive = false;
                world_wake_all(&world);        // anything resting on the bird should fall, not float
            }
            bird_idx = -1;
            trail_count = 0;
            haptic_event(VIBE_RELOAD);         // new bird in the pouch
            set_state(STATE_AIMING);
        }
        break;
    }

    // level clear
    if (world_pigs_alive(&world) == 0) {
        if (clear_frames < 0) {
            clear_frames = 0;
            haptic_event(VIBE_BEST);           // level cleared: celebration buzz
            stars = shots <= STARS_3_MAX_SHOTS ? 3 : shots <= STARS_2_MAX_SHOTS ? 2 : 1;
        } else {
            clear_frames++;
        }
    }

    fx_update();
    view = world;          // snapshot for the renderer
}

bool game_is_aiming(void) {
    return state == STATE_AIMING;
}

void game_physics(void) {
    world_step(&world, PHYS_DT);
}

void game_draw(char *framebuffer) {
    scene_t s;
    s.world = &view;
    s.bird_idx = bird_idx;
    s.aiming = (state == STATE_AIMING);
    s.aim_angle = input.angle_deg;
    s.aim_power = input.power;

    // after a shot the empty pouch snaps forward and wobbles to a stop
    float t = (float)state_frames / 60.0f;
    s.band_kick = s.aiming ? 0.0f
                : -fired_power * SLING_MAX_PULL * expf(-7.0f * t) * cosf(42.0f * t);

    s.trail = trail;  s.trail_count = trail_count;
    s.score = score;
    s.shots = shots;
    s.pigs_left = world_pigs_alive(&view);
    s.clear_frames = clear_frames;
    s.stars = stars;
    s.frame = frame;
    render_scene(&s, framebuffer);
}
////////// END AI-GENERATED CODE //////////
