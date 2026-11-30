// Reinforcement-learning environment worker for TH075.
//
// One worker process runs one game instance (the PE image has a fixed base, so
// one per process). It boots the retail game, navigates VS COM to the
// configured P1 character and CPU opponent, and stops at the first Fighting
// frame of the match. That process becomes a *zygote*: every episode is a
// fork() of it, so all episodes start from the same match start. Each episode
// installs its own CRT rand state, which is equivalent to a different boot
// time and makes the CPU behave differently per episode. Forking is only an
// environment reset; the policy never looks ahead.
//
// Inside an episode, the trainer is asked for an action at every decision
// point during the Fighting phase. An action is a short sequence of frames of
// facing-relative directions and button presses (see the action table); it is
// converted to physical keyboard state each frame, so everything the game
// records is ordinary 1P input. The episode ends when either side has lost
// its last round, or after max_episode_frames (truncation).
//
// Modes: env (default), --describe (print actions and observation layout as
// JSON), --selftest (run every action from the match start and report which
// command the game parsed).
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "game.h"
#include "policy.h"
#include "protocol.h"
#include "runtime.h"
#include <sys/mman.h>
#include <sys/stat.h>

// ---------------------------------------------------------------- options
enum { MODE_ENV, MODE_DESCRIBE, MODE_SELFTEST, MODE_DEMO, MODE_PLAYBACK, MODE_ARCADE_RUN, MODE_STORY_RUN };
static struct {
    int mode;
    const char *game_dir;
    int fd_in, fd_out;
    int character, opponent, difficulty;
    int decision_frames;
    int max_episode_frames;
    uint32_t seed;
    int worker;
    uint32_t boot_ms;
    int verbose;
    const char *rollout_shm, *weights_dir;
    int rollout_cap;
    int demo;                 // --demo N: play N episodes with --weights and save each as a replay
    const char *demo_weights;
    int demo_greedy;
    int arcade;               // --arcade N: play N Arcade runs with the policies in --bundle
    const char *bundle;
    int story_stage;          // --story-stage S: episodes are Story stage S (1..7) instead of VS COM
    int story_unlock;         // --story-unlock: raise P1's highest Story stage to 7 in memory (training only)
    int story_run;            // --story-run N: play N complete Story runs from stage 1 with --bundle
    int story_round;          // --story-round R: start episodes when the boss has R rounds left
    const char *warmup;       // --warmup-weights FILE: policy that plays the stage up to that round
    int story_refill;         // --story-refill: mid-stage starts give P1 full health and two rounds (training only)
    int trace_damage;         // --trace-damage: log every hit P1 takes in episodes (diagnostics)
    int story_boss_hp;        // --story-boss-hp H: mid-stage starts set the boss's health to H (training only)
    int story_stock;          // --story-stock N: Story episodes start with N stock (training only; -1: as reached)
    int story_save_replay;    // --story-save-replay: after a clear, go through the ending and save the replay
    int run_offset;           // --run-offset K: Story/Arcade runs are numbered from K (to replay one run)
    const char *trace_state;  // --trace-state FILE: one line per Fighting frame of every battle (diagnostics)
    // (fields below are zero-initialized; keep the positional initializer above in step with the ones before)
    int story_end_round;      // --story-end-round R: an episode is won once the boss has R rounds left (training only)
    int story_wait_action;    // --story-wait-action A: after the warm-up P1 stands still until the boss is in action A
    float story_wait_y;       // --story-wait-y Y: ... at height Y or more; episodes start there (training only)
    const char *warmup_bundle;  // --warmup-bundle DIR: the warm-up plays a bundle's members (policy-stageSS[-rRR].bin) instead
    int story_p1_hp_min;      // --story-p1-hp LO:HI: every episode starts with P1's health drawn from [LO, HI] (training only)
    int story_p1_hp_max;
    float story_p1_one_round; // --story-p1-one-round P: ... and with one round instead of two with probability P (training only)
} opt = {MODE_ENV, 0, 3, 4, CH_SAKUYA, CH_YOUMU, 1, 2, 10800, 1, 0, 123456, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, -1, 0, 0, 0};

static void logf_(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "[env %d] ", opt.worker);
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
}
#define FAIL(...) do { logf_("FATAL: " __VA_ARGS__); _exit(70); } while (0)

// ---------------------------------------------------------------- keys (config.ini 1P defaults)
enum { DIK_UP = 0x15, DIK_DOWN = 0x31, DIK_LEFT = 0x22, DIK_RIGHT = 0x24,
       DIK_A = 0x10, DIK_B = 0x11, DIK_C = 0x12, DIK_D = 0x20, DIK_PAUSE = 0x57 };
enum { BTN_A = 1, BTN_B = 2, BTN_C = 4, BTN_D = 8 };

// ---------------------------------------------------------------- action table
// One frame of input: numpad direction relative to P1's facing (6 = toward
// the facing side) and a button mask pressed on that frame. Buttons only
// register on the frame they go down, so every action ends with a frame that
// releases all buttons.
typedef struct { uint8_t dir, btn; } Frame;
typedef struct {
    char name[16];
    int expect_cmd;   // command id the game should parse (Fighter +0x511), -1 if none
    int len;
    Frame f[10];
} Action;

#define MAX_ACTIONS 96
static Action g_actions[MAX_ACTIONS];
static int g_nactions;

static void add_action(const char *name, int expect, const char *dirs, const int *btns) {
    if (g_nactions >= MAX_ACTIONS) FAIL("action table full");
    Action *a = &g_actions[g_nactions++];
    snprintf(a->name, sizeof a->name, "%s", name);
    a->expect_cmd = expect;
    a->len = strlen(dirs);
    for (int i = 0; i < a->len; i++) { a->f[i].dir = dirs[i] - '0'; a->f[i].btn = btns ? btns[i] : 0; }
}
// Motion command ending in button `b`: directions `motion`, the button on an
// extra frame that holds the last direction, then a neutral release frame.
static void add_motion(const char *name, int expect, const char *motion, int b) {
    char dirs[12];
    int btns[12] = {0};
    int n = strlen(motion);
    memcpy(dirs, motion, n);
    dirs[n] = motion[n - 1]; btns[n] = b;
    dirs[n + 1] = '5';
    dirs[n + 2] = 0;
    add_action(name, expect, dirs, btns);
}
static void build_actions(int character) {
    static const char dirs[] = "564231897";
    static const char *bname[] = {"", "A", "B", "C", "D"};
    static const int bmask[] = {0, BTN_A, BTN_B, BTN_C, BTN_D};
    // Atomic actions: hold a direction for one decision period, optionally
    // pressing one button on its first frame.
    for (int d = 0; d < 9; d++)
        for (int b = 0; b < 5; b++) {
            char name[8], ds[12];
            int bs[12] = {0};
            snprintf(name, sizeof name, "%c%s", dirs[d], bname[b]);
            for (int i = 0; i < opt.decision_frames; i++) ds[i] = dirs[d];
            ds[opt.decision_frames] = 0;
            bs[0] = bmask[b];
            add_action(name, -1, ds, bs);
        }
    // Movement commands shared by every character (src/characters/CharacterInputPollingFamily.cpp).
    add_action("66", 1, "565666", 0);
    add_action("44", 2, "54544", 0);
    add_action("hj8", 3, "5288", 0);
    add_action("hj7", 4, "5277", 0);
    add_action("hj9", 5, "5299", 0);
    if (character == CH_SAKUYA) {
        // SakuyaFighter::PollCommands: pattern -> command id.
        add_motion("236A", 10, "236", BTN_A); add_motion("236B", 11, "236", BTN_B);
        add_motion("236C", 12, "236", BTN_C); add_motion("236D", 13, "236", BTN_D);
        add_motion("214A", 20, "214", BTN_A); add_motion("214B", 21, "214", BTN_B);
        add_motion("214D", 23, "214", BTN_D);
        add_motion("623A", 30, "623", BTN_A); add_motion("623B", 31, "623", BTN_B);
        add_motion("421A", 40, "421", BTN_A); add_motion("421B", 41, "421", BTN_B);
        add_motion("421C", 42, "421", BTN_C);
        add_motion("22A", 100, "252", BTN_A); add_motion("22B", 101, "252", BTN_B);
        add_motion("22C", 102, "252", BTN_C); add_motion("22D", 103, "252", BTN_D);
        add_motion("236236D", 113, "236236", BTN_D);
    } else {
        FAIL("no command table for character %d yet", character);
    }
}

// Physical keys for one action frame, given P1's current facing.
static void emit_frame(Frame fr, int facing) {
    int rx = (fr.dir == 1 || fr.dir == 4 || fr.dir == 7) ? -1 : (fr.dir == 3 || fr.dir == 6 || fr.dir == 9) ? 1 : 0;
    int px = rx * (facing >= 0 ? 1 : -1);
    if (px < 0) g_keys[DIK_LEFT] = 0x80;
    if (px > 0) g_keys[DIK_RIGHT] = 0x80;
    if (fr.dir >= 1 && fr.dir <= 3) g_keys[DIK_DOWN] = 0x80;
    if (fr.dir >= 7 && fr.dir <= 9) g_keys[DIK_UP] = 0x80;
    if (fr.btn & BTN_A) g_keys[DIK_A] = 0x80;
    if (fr.btn & BTN_B) g_keys[DIK_B] = 0x80;
    if (fr.btn & BTN_C) g_keys[DIK_C] = 0x80;
    if (fr.btn & BTN_D) g_keys[DIK_D] = 0x80;
}

// ---------------------------------------------------------------- observation
// Egocentric and mirrored: x grows toward the side P1 faces, positions are
// relative to P1. obs[0..3] carry integer ids (P1 action, opponent action,
// previous agent action, opponent character); everything else is a scaled float.
// The CPU AI's private decision state is deliberately not observed.
static const uint32_t k_frame_flags[] = {0x1, 0x2, 0x4, 0x10, 0x20, 0x40, 0x80, 0x100, 0x800, 0x1000, 0x2000, 0x4000, 0x100000};
static const uint32_t k_attack_flags[] = {0x1, 0x2, 0x4, 0x8, 0x10, 0x20, 0x80, 0x100, 0x400, 0x40000, 0x80000, 0x100000, 0x200000, 0x400000};
#define NOBJ 10        // object slots in the version-2 part of the observation
#define NOBJ_EXTRA 14  // further slots appended in version 3
#define GRID_W 8       // hostile-bullet density grid around P1 (version 3)
#define GRID_H 6
#define GRID_CELL_X 160.0f  // the grid spans the whole 1280-pixel stage width around P1
#define GRID_CELL_Y 80.0f

typedef struct { float *o; int n; char (*names)[32]; } ObsBuilder;
static void put(ObsBuilder *b, const char *name, float v) {
    if (b->n >= OBS_DIM) FAIL("observation overflow at %s", name);
    if (!isfinite(v)) v = 0;
    if (b->n >= OBS_INTS) {  // scaled features; the leading integer ids stay exact
        if (v > 50) v = 50;
        if (v < -50) v = -50;
    }
    if (b->names) snprintf(b->names[b->n], 32, "%s", name);
    b->o[b->n++] = v;
}
static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

typedef struct { float l, t, r, b; int n; } Box;
// World rectangle of a frame-relative box (BattleCollision.cpp transform), then
// expressed relative to P1 (sx, sy) and mirrored by P1's facing `dir`.
static void box_rel(uint32_t actor, uint32_t rect, float sx, float sy, int dir, Box *acc) {
    float x = ceilf(RDF(actor + A_X)), y = ceilf(RDF(actor + A_Y));
    int facing = RD8(actor + A_FACING);
    int32_t L = RD32(rect), T = RD32(rect + 4), R = RD32(rect + 8), B = RD32(rect + 12);
    float wl = facing == 1 ? x + L : x - R, wr = facing == 1 ? x + R : x - L;
    float wt = y - B, wb = y - T;  // height above ground
    float rl = (wl - sx) * dir, rr = (wr - sx) * dir;
    if (rl > rr) { float t = rl; rl = rr; rr = t; }
    float rt = wt - sy, rb = wb - sy;
    if (!acc->n) { acc->l = rl; acc->r = rr; acc->t = rt; acc->b = rb; }
    else {
        if (rl < acc->l) acc->l = rl;
        if (rr > acc->r) acc->r = rr;
        if (rt < acc->t) acc->t = rt;
        if (rb > acc->b) acc->b = rb;
    }
    acc->n++;
}
static int vec_count(uint32_t v, uint32_t elem) {
    uint32_t first = RDU32(v + VEC_FIRST), last = RDU32(v + VEC_LAST);
    if (!first || last < first) return 0;
    uint32_t n = (last - first) / elem;
    return n > 32 ? 32 : (int)n;
}
static void boxes(uint32_t actor, uint32_t fi, int which, float sx, float sy, int dir, Box *out) {
    memset(out, 0, sizeof *out);
    if (!fi) return;
    uint32_t v = fi + which;
    int n = vec_count(v, 16);
    uint32_t first = RDU32(v + VEC_FIRST);
    for (int i = 0; i < n; i++) box_rel(actor, first + 16 * i, sx, sy, dir, out);
}
static void put_box(ObsBuilder *b, const char *prefix, const Box *bx) {
    char n[32];
    snprintf(n, sizeof n, "%s_l", prefix); put(b, n, bx->n ? bx->l / 320 : 0);
    snprintf(n, sizeof n, "%s_t", prefix); put(b, n, bx->n ? bx->t / 240 : 0);
    snprintf(n, sizeof n, "%s_r", prefix); put(b, n, bx->n ? bx->r / 320 : 0);
    snprintf(n, sizeof n, "%s_b", prefix); put(b, n, bx->n ? bx->b / 240 : 0);
}
static void put_fighter(ObsBuilder *b, const char *p, uint32_t f, float sx, float sy, int dir) {
    char n[32];
#define PUT(field, value) do { snprintf(n, sizeof n, "%s_%s", p, field); put(b, n, value); } while (0)
    float x = RDF(f + A_X), y = RDF(f + A_Y);
    int facing = RD8(f + A_FACING);
    PUT("x_abs", (x - 640) / 640 * dir);
    PUT("y", y / 240);
    PUT("dx", (x - sx) * dir / 640);
    PUT("dy", (y - sy) / 240);
    PUT("vx", facing * RDF(f + A_VX) * dir / 10);
    PUT("vy", RDF(f + A_VY) / 10);
    PUT("facing", facing * dir);
    PUT("anim_stage", clampf(RD16(f + A_ANIM_STAGE) / 16.0f, 0, 4));
    PUT("anim_frame", clampf(RD16(f + A_ANIM_FRAME) / 64.0f, 0, 4));
    PUT("hitstop", RD16(f + A_HITSTOP) / 30.0f);
    PUT("hit_invuln", RD16(f + A_HIT_INVULN) / 60.0f);
    PUT("throw_invuln", RD16(f + A_THROW_INVULN) / 60.0f);
    PUT("graze", RD16(f + A_GRAZE) / 60.0f);
    PUT("health", RD16(f + F_HEALTH) / 10000.0f);
    PUT("recoverable", RD16(f + F_RECOVERABLE) / 10000.0f);
    PUT("spirit", RD16(f + F_SPIRIT) / 1000.0f);
    PUT("spirit_cooldown", RD16(f + F_SPIRIT_COOLDOWN) / 200.0f);
    PUT("spell_power", RDF(f + F_SPELL_POWER) / 1000.0f);
    PUT("bombs", RD8(f + F_BOMBS) / 2.0f);
    PUT("combo_count", RD16(f + F_COMBO_COUNT) / 20.0f);
    PUT("combo_damage", RD16(f + F_COMBO_DAMAGE) / 5000.0f);
    PUT("combo_rate", RDF(f + F_COMBO_RATE));
    PUT("flash", RD16(f + F_FLASH) / 60.0f);
    PUT("freeze_timer", RD16(f + F_FREEZE_TIMER) / 60.0f);
    PUT("spell_timer", RD16(f + F_SPELL_TIMER) / 2000.0f);
    PUT("spell_expired", RDU8(f + F_SPELL_EXPIRED) != 0);
    PUT("rounds", RD8(f + F_ROUNDS) / 2.0f);
    PUT("guard_cooldown", RD16(f + F_GUARD_COOLDOWN) / 60.0f);
    uint32_t fi = RDU32(f + A_FRAME_INFO);
    uint32_t flags = fi ? RDU32(fi + FI_FLAGS) : 0, aflags = fi ? RDU32(fi + FI_ATTACK_FLAGS) : 0;
    for (size_t i = 0; i < sizeof k_frame_flags / sizeof k_frame_flags[0]; i++) {
        char fn[16]; snprintf(fn, sizeof fn, "ff%x", k_frame_flags[i]); PUT(fn, (flags & k_frame_flags[i]) != 0);
    }
    for (size_t i = 0; i < sizeof k_attack_flags / sizeof k_attack_flags[0]; i++) {
        char fn[16]; snprintf(fn, sizeof fn, "af%x", k_attack_flags[i]); PUT(fn, (aflags & k_attack_flags[i]) != 0);
    }
    PUT("damage", fi ? RD16(fi + FI_DAMAGE) / 1000.0f : 0);
    PUT("guard_damage", fi ? RD16(fi + FI_GUARD_DAMAGE) / 1000.0f : 0);
    Box hit, hurt, body;
    boxes(f, fi, FI_HIT_BOXES, sx, sy, dir, &hit);
    boxes(f, fi, FI_HURT_BOXES, sx, sy, dir, &hurt);
    memset(&body, 0, sizeof body);
    if (fi) box_rel(f, fi + FI_BODY_BOX, sx, sy, dir, &body);
    PUT("n_hit", hit.n / 4.0f);
    PUT("n_hurt", hurt.n / 4.0f);
    snprintf(n, sizeof n, "%s_hit", p); put_box(b, n, &hit);
    snprintf(n, sizeof n, "%s_hurt", p); put_box(b, n, &hurt);
    snprintf(n, sizeof n, "%s_body", p); put_box(b, n, &body);
#undef PUT
}

typedef struct { uint32_t obj; int self, hit; float dist; } ObjRef;
// Objects owned by fighter f: four VC7.1 deques of CharacterObject* in its
// EffectManagerLifetimeF161 (src/battle/EffectManagerLifetimeF161.hpp).
static int collect_objects(uint32_t f, int self, float sx, float sy, ObjRef *out, int n, int max) {
    uint32_t mgr = RDU32(f + F_OWNED_OBJECTS);
    if (!mgr) return n;
    for (int l = 0; l < 4; l++) {
        uint32_t dq = mgr + OBJECT_LISTS + 20 * l;
        uint32_t map = RDU32(dq + DEQ_MAP), mapsize = RDU32(dq + DEQ_MAPSIZE);
        uint32_t off = RDU32(dq + DEQ_OFF), size = RDU32(dq + DEQ_SIZE);
        if (!map || !mapsize || size > 1024) continue;
        for (uint32_t i = 0; i < size && n < max; i++) {
            uint32_t k = off + i;
            uint32_t blk = RDU32(map + 4 * ((k / 4) % mapsize));
            if (!blk) continue;
            uint32_t o = RDU32(blk + 4 * (k % 4));
            if (!o) continue;
            float dx = RDF(o + A_X) - sx, dy = RDF(o + A_Y) - sy;
            uint32_t fi = RDU32(o + A_FRAME_INFO);
            out[n].obj = o; out[n].self = self; out[n].dist = dx * dx + dy * dy;
            out[n].hit = fi && vec_count(fi + FI_HIT_BOXES, 16) > 0;
            n++;
        }
    }
    return n;
}
// Objects with an attack box come first (most are purely visual), then by distance.
static int cmp_obj(const void *a, const void *b) {
    const ObjRef *p = a, *q = b;
    if (p->hit != q->hit) return q->hit - p->hit;
    return p->dist < q->dist ? -1 : p->dist > q->dist;
}
static void put_object_slot(ObsBuilder *b0, int i, const ObjRef *refs, int n, float sx, float sy, int dir) {
    ObsBuilder *bp = b0;
    {
        char p[16], nm[32];
        snprintf(p, sizeof p, "obj%d", i);
#define PUTO(field, value) do { snprintf(nm, sizeof nm, "%s_%s", p, field); put(bp, nm, value); } while (0)
        if (i < n) {
            uint32_t ob = refs[i].obj, fi = RDU32(ob + A_FRAME_INFO);
            int facing = RD8(ob + A_FACING);
            Box hit;
            boxes(ob, fi, FI_HIT_BOXES, sx, sy, dir, &hit);
            PUTO("present", 1);
            PUTO("mine", refs[i].self);
            PUTO("dx", (RDF(ob + A_X) - sx) * dir / 640);
            PUTO("dy", (RDF(ob + A_Y) - sy) / 240);
            PUTO("vx", facing * RDF(ob + A_VX) * dir / 10);
            PUTO("vy", RDF(ob + A_VY) / 10);
            PUTO("has_hit", hit.n > 0);
            put_box(bp, p, &hit);
            PUTO("damage", fi ? RD16(fi + FI_DAMAGE) / 1000.0f : 0);
            PUTO("hits_left", clampf(RD16(ob + 0x80) / 5.0f, -1, 2));
        } else {
            static const char *fields[] = {"present", "mine", "dx", "dy", "vx", "vy", "has_hit", "l", "t", "r", "b", "damage", "hits_left"};
            for (int k = 0; k < 13; k++) PUTO(fields[k], 0);
        }
#undef PUTO
    }
}

static int g_last_action = -1;
static uint32_t g_ep_frames;
// Frames that normalize episode_progress: the episode cap the playing policy
// was trained with (bundle members carry it in "<member>.frames"), else ours.
static uint32_t g_obs_max_frames;
static void member_frames(const char *policy_path) {
    char p[1100];
    snprintf(p, sizeof p, "%s.frames", policy_path);
    FILE *f = fopen(p, "r");
    unsigned v = 0;
    if (f) { if (fscanf(f, "%u", &v) != 1) v = 0; fclose(f); }
    g_obs_max_frames = v;
}
static int g_obj_total;  // objects seen at the last observation (diagnostics)
static void build_obs(float *o, char (*names)[32]) {
    ObsBuilder b = {o, 0, names};
    uint32_t f0 = fighter(0), f1 = fighter(1);
    float sx = RDF(f0 + A_X), sy = RDF(f0 + A_Y);
    int dir = RD8(f0 + A_FACING) >= 0 ? 1 : -1;
    put(&b, "int_p1_action", RD16(f0 + A_ACTION));
    put(&b, "int_p2_action", RD16(f1 + A_ACTION));
    put(&b, "int_last_action", g_last_action + 1);
    put(&b, "int_opponent", RD8(G_PLAYER_ID + 1));
    put_fighter(&b, "p1", f0, sx, sy, dir);
    put_fighter(&b, "p2", f1, sx, sy, dir);
    ObjRef refs[256];
    int n = collect_objects(f0, 1, sx, sy, refs, 0, 256);
    n = collect_objects(f1, 0, sx, sy, refs, n, 256);
    g_obj_total = n;
    qsort(refs, n, sizeof refs[0], cmp_obj);
    for (int i = 0; i < NOBJ; i++) put_object_slot(&b, i, refs, n, sx, sy, dir);
    put(&b, "dist_x", fabsf(RDF(f1 + A_X) - sx) / 640);
    put(&b, "dist_y", (RDF(f1 + A_Y) - sy) / 240);
    put(&b, "episode_progress",
        fminf((float)g_ep_frames / (float)(g_obs_max_frames ? g_obs_max_frames : (uint32_t)opt.max_episode_frames), 1.0f));
    // Version 3: more object slots, then counts of the opponent's objects with an
    // attack box in an 8x6 grid around P1: 160-pixel columns from -640 to +640
    // along P1's facing, 80-pixel rows from -40 to +440 relative to P1.
    for (int i = NOBJ; i < NOBJ + NOBJ_EXTRA; i++) put_object_slot(&b, i, refs, n, sx, sy, dir);
    float grid[GRID_W * GRID_H] = {0};
    for (int i = 0; i < n; i++) {
        if (refs[i].self || !refs[i].hit) continue;
        float rx = (RDF(refs[i].obj + A_X) - sx) * dir, ry = RDF(refs[i].obj + A_Y) - sy;
        int gx = (int)floorf((rx + GRID_W * GRID_CELL_X / 2) / GRID_CELL_X), gy = (int)floorf((ry + 40.0f) / GRID_CELL_Y);
        if (gx >= 0 && gx < GRID_W && gy >= 0 && gy < GRID_H) grid[gy * GRID_W + gx] += 1;
    }
    for (int k = 0; k < GRID_W * GRID_H; k++) {
        char nm[32];
        snprintf(nm, sizeof nm, "grid_%d_%d", k % GRID_W, k / GRID_W);
        put(&b, nm, fminf(grid[k], 8.0f) / 4.0f);
    }
    // Story stock: when P1's rounds run out, one stock refills them (0 outside Story).
    put(&b, "story_stock", RD8(G_COMBAT_MODE) == MODE_STORY ? RD8(G_STORY_STOCK) / 4.0f : 0.0f);
    if (b.n != OBS_DIM) FAIL("observation has %d entries, protocol.h says %d", b.n, OBS_DIM);
}

// ---------------------------------------------------------------- pipes
static void write_full(int fd, const void *p, size_t n) {
    const char *c = p;
    while (n) {
        ssize_t w = write(fd, c, n);
        if (w < 0 && errno == EINTR) continue;
        if (w <= 0) _exit(71);  // trainer gone
        c += w; n -= w;
    }
}
static int read_full(int fd, void *p, size_t n) {
    char *c = p;
    while (n) {
        ssize_t r = read(fd, c, n);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return 0;
        c += r; n -= r;
    }
    return 1;
}
static uint32_t g_seq;
static void msg_init(EnvMsg *m, int type) {
    memset(m, 0, sizeof *m);
    m->magic = PROTO_MAGIC; m->type = type; m->version = PROTO_VERSION;
    m->msg_size = sizeof *m; m->obs_dim = OBS_DIM; m->n_actions = g_nactions;
    m->seq = ++g_seq;
    m->opponent = (uint8_t)opt.opponent;
}

// ---------------------------------------------------------------- episode state
static struct {
    uint32_t episode, seed, decisions;
    const Action *cur;
    int pos;
    int16_t hp[2], spirit[2];
    int8_t rounds[2], stock;
    float dealt, taken, sp_drained, sp_lost, dealt_obj;
    int rw, rl;
    int primed;
} ep;

// An actor (fighter or object) hit this frame when its collisionResult is Hit
// or ConditionalHit while the snapshot of the last collision pass is still
// None: the game lets an actor hit only with that snapshot clear
// (BattleScene::ResolveAttackHitboxes), and the hit sets collisionResult.
static int fresh_hit(uint32_t a) {
    int cr = (int)RDU32(a + A_COLLISION);
    return (cr == 1 || cr == 7) && RDU32(a + A_SAVED_COLLISION) == 0;
}
// Share of this frame's damage to the boss that P1's objects (knives, spell
// projectiles) dealt rather than P1's body: 1 when only objects hit, 0.5 when
// both did, 0 otherwise.
static float object_hit_share(uint32_t f0, char *who, size_t whosz) {
    ObjRef refs[256];
    int n = collect_objects(f0, 1, 0, 0, refs, 0, 256), objs = 0, body = fresh_hit(f0), w = 0;
    if (who) { who[0] = 0; if (body) w = snprintf(who, whosz, "body"); }
    for (int i = 0; i < n; i++) {
        if (!fresh_hit(refs[i].obj)) continue;
        objs++;
        if (who && w < (int)whosz - 16) w += snprintf(who + w, whosz - w, "%sobj %d", w ? " " : "", RD16(refs[i].obj + A_ACTION));
    }
    return objs ? (body ? 0.5f : 1.0f) : 0.0f;
}

// --trace-damage: one line per health loss of P1 within a round: damage, P1
// action before and after, boss action, and the nearest opponent object with
// an attack box (its action is the effect id) with its distance, plus the
// number of such objects within 100 pixels; and one line per health loss of
// the boss with P1's action and both positions.
static void trace_damage(uint32_t f0, uint32_t f1) {
    static int16_t last_hp = -1, last_act;
    static int last_rounds = -1;
    int16_t hp = RD16(f0 + F_HEALTH);
    int rounds = RD8(f0 + F_ROUNDS);
    if (last_hp >= 0 && rounds == last_rounds && hp < last_hp) {
        float sx = RDF(f0 + A_X), sy = RDF(f0 + A_Y);
        ObjRef refs[256];
        int n = collect_objects(f1, 0, sx, sy, refs, 0, 256), best = -1, near = 0;
        for (int i = 0; i < n; i++) {
            if (!refs[i].hit) continue;
            if (refs[i].dist < 100.0f * 100.0f) near++;
            if (best < 0 || refs[i].dist < refs[best].dist) best = i;
        }
        logf_("damage %d: P1 action %d -> %d at (%.0f,%.0f), boss action %d dist %.0f, nearest object %d at %.0f, %d within 100, boss rounds %d",
              last_hp - hp, last_act, RD16(f0 + A_ACTION), sx, sy, RD16(f1 + A_ACTION), fabsf(RDF(f1 + A_X) - sx),
              best >= 0 ? RD16(refs[best].obj + A_ACTION) : -1, best >= 0 ? sqrtf(refs[best].dist) : -1.0f, near,
              RD8(f1 + F_ROUNDS));
    }
    last_hp = hp; last_rounds = rounds; last_act = RD16(f0 + A_ACTION);
    // Damage P1 deals, with where the boss was.
    static int16_t last_bhp = -1;
    static int last_brounds = -1;
    int16_t bhp = RD16(f1 + F_HEALTH);
    int brounds = RD8(f1 + F_ROUNDS);
    if (last_bhp >= 0 && brounds == last_brounds && bhp < last_bhp) {
        // Which of P1's actors hit (as counted for dmg_dealt_obj).
        char who[256];
        object_hit_share(f0, who, sizeof who);
        logf_("dealt %d: P1 action %d at (%.0f,%.0f), boss action %d at (%.0f,%.0f), boss hp %d rounds %d | by %s",
              last_bhp - bhp, RD16(f0 + A_ACTION), RDF(f0 + A_X), RDF(f0 + A_Y), RD16(f1 + A_ACTION),
              RDF(f1 + A_X), RDF(f1 + A_Y), bhp, brounds, who[0] ? who : "unknown");
    }
    last_bhp = bhp; last_brounds = brounds;
    // Every 30 frames: the boss's state and whether it can be hit at all.
    if (g_frame % 30 == 0) {
        uint32_t fi = RDU32(f1 + A_FRAME_INFO);
        logf_("state: boss action %d stage %d at (%.0f,%.0f) hurt boxes %d hp %d rounds %d invuln %d | P1 action %d at (%.0f,%.0f) hp %d rounds %d",
              RD16(f1 + A_ACTION), RD16(f1 + A_ANIM_STAGE), RDF(f1 + A_X), RDF(f1 + A_Y),
              fi ? vec_count(fi + FI_HURT_BOXES, 16) : -1, bhp, brounds, RD16(f1 + A_HIT_INVULN), RD16(f0 + A_ACTION),
              RDF(f0 + A_X), RDF(f0 + A_Y), hp, rounds);
    }
}

static void account(uint32_t f0, uint32_t f1) {
    uint32_t f[2] = {f0, f1};
    for (int s = 0; s < 2; s++) {
        int16_t hp = RD16(f[s] + F_HEALTH), sp = RD16(f[s] + F_SPIRIT);
        int8_t r = RD8(f[s] + F_ROUNDS);
        if (ep.primed) {
            if (hp < ep.hp[s]) {
                if (s) {
                    ep.dealt += ep.hp[s] - hp;
                    ep.dealt_obj += (ep.hp[s] - hp) * object_hit_share(f0, 0, 0);
                } else ep.taken += ep.hp[s] - hp;
            }
            if (sp < ep.spirit[s]) { if (s) ep.sp_drained += ep.spirit[s] - sp; else ep.sp_lost += ep.spirit[s] - sp; }
            if (r < ep.rounds[s]) { if (s) ep.rw += ep.rounds[s] - r; else ep.rl += ep.rounds[s] - r; }
        }
        ep.hp[s] = hp; ep.spirit[s] = sp; ep.rounds[s] = r;
    }
    // In Story, losing P1's last round with stock left uses one stock and
    // refills the rounds within the same frame, so the round counter never
    // shows that loss: count stock spent as rounds lost.
    int8_t stock = RD8(G_COMBAT_MODE) == MODE_STORY ? RD8(G_STORY_STOCK) : 0;
    if (ep.primed && stock < ep.stock) ep.rl += ep.stock - stock;
    ep.stock = stock;
    ep.primed = 1;
}
// Fill a STEP message for the current state and consume the reward accumulators.
static void fill_msg(EnvMsg *mp, int done, int truncated, int outcome) {
    EnvMsg m;
    msg_init(&m, MSG_STEP);
    uint32_t f0 = fighter(0), f1 = fighter(1);
    m.episode = ep.episode; m.decision = ep.decisions; m.episode_frames = g_ep_frames; m.episode_seed = ep.seed;
    m.done = done; m.truncated = truncated; m.outcome = outcome;
    m.rounds_won = ep.rw; m.rounds_lost = ep.rl;
    m.p1_rounds = RD8(f0 + F_ROUNDS); m.p2_rounds = RD8(f1 + F_ROUNDS);
    m.p1_hp = RD16(f0 + F_HEALTH); m.p2_hp = RD16(f1 + F_HEALTH);
    m.dmg_dealt = ep.dealt; m.dmg_taken = ep.taken; m.spirit_drained = ep.sp_drained; m.spirit_lost = ep.sp_lost;
    m.dmg_dealt_obj = ep.dealt_obj;
    build_obs(m.obs, 0);
    ep.dealt = ep.taken = ep.sp_drained = ep.sp_lost = ep.dealt_obj = 0;
    ep.rw = ep.rl = 0;
    *mp = m;
}
static void send_step(int done, int truncated, int outcome) {
    EnvMsg m;
    fill_msg(&m, done, truncated, outcome);
    write_full(opt.fd_out, &m, sizeof m);
}

// ---------------------------------------------------------------- rollout mode
// State shared by the zygote and its episode children (MAP_SHARED), so a
// rollout continues across episode boundaries.
typedef struct {
    uint32_t weights_version, steps_left, write_index, episodes_done, greedy, active;
} RolloutCtl;
static RolloutCtl *g_ctl;
static RolloutRec *g_recs;
static Policy g_policy;
static uint32_t g_policy_version = 0xffffffffu;
static uint64_t g_rng[2];

static uint64_t rng_next(void) {  // xorshift128+
    uint64_t s1 = g_rng[0];
    const uint64_t s0 = g_rng[1];
    g_rng[0] = s0;
    s1 ^= s1 << 23;
    g_rng[1] = s1 ^ s0 ^ (s1 >> 17) ^ (s0 >> 26);
    return g_rng[1] + s0;
}
static void rollout_setup(void) {
    int fd = open(opt.rollout_shm, O_RDWR);
    if (fd < 0) FAIL("cannot open %s", opt.rollout_shm);
    size_t bytes = (size_t)opt.rollout_cap * sizeof(RolloutRec);
    struct stat stt;
    if (fstat(fd, &stt) || (size_t)stt.st_size < bytes) FAIL("%s is smaller than %zu bytes", opt.rollout_shm, bytes);
    g_recs = mmap(0, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (g_recs == MAP_FAILED) FAIL("mmap rollout file: %s", strerror(errno));
    g_ctl = mmap(0, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (g_ctl == MAP_FAILED) FAIL("mmap control page");
    memset(g_ctl, 0, sizeof *g_ctl);
}
static void ensure_policy(uint32_t version) {
    if (version == g_policy_version) return;
    char path[1024];
    snprintf(path, sizeof path, "%s/policy-%08u.bin", opt.weights_dir, version);
    const char *err = "";
    if (g_policy_version != 0xffffffffu) policy_free(&g_policy);
    if (policy_load(&g_policy, path, &err)) FAIL("%s: %s", path, err);
    if (g_policy.obs_dim != OBS_DIM || g_policy.obs_ints != OBS_INTS || g_policy.n_actions != g_nactions)
        FAIL("%s does not match this worker (obs %d/%d, actions %d/%d)", path, g_policy.obs_dim, OBS_DIM,
             g_policy.n_actions, g_nactions);
    g_policy_version = version;
}
static RolloutRec *next_rec(void) {
    if ((int)g_ctl->write_index >= opt.rollout_cap) FAIL("rollout buffer full (%d records)", opt.rollout_cap);
    return &g_recs[g_ctl->write_index++];
}
// Episode end or abort: one record without an action.
static void rollout_end_record(const EnvMsg *m) {
    RolloutRec *r = next_rec();
    r->msg = *m; r->action = -1; r->logp = 0; r->weights_version = g_ctl->weights_version;
    g_ctl->episodes_done++;
}
// Decision point in rollout mode; returns the action to execute.
static int rollout_decide(void) {
    EnvMsg m;
    fill_msg(&m, 0, 0, OUTCOME_NONE);
    if (g_ctl->steps_left == 0) {
        RolloutRec *r = next_rec();
        r->msg = m; r->action = -1; r->logp = 0; r->weights_version = g_ctl->weights_version;
        DoneMsg d = {PROTO_MAGIC, MSG_ROLLOUT_DONE, g_ctl->write_index, g_ctl->episodes_done};
        write_full(opt.fd_out, &d, sizeof d);
        CmdMsg c;
        if (!read_full(opt.fd_in, &c, sizeof c)) _exit(72);
        if (c.magic != PROTO_MAGIC || c.type != CMD_COLLECT || c.steps == 0) FAIL("bad command");
        g_ctl->weights_version = c.weights_version;
        g_ctl->steps_left = c.steps;
        g_ctl->greedy = c.greedy;
        g_ctl->write_index = 0;
        g_ctl->episodes_done = 0;
        fill_msg(&m, 0, 0, OUTCOME_NONE);  // the same decision, rewards already reported
    }
    ensure_policy(g_ctl->weights_version);
    float logits[MAX_ACTIONS], logp;
    policy_logits(&g_policy, m.obs, logits);
    double u = (rng_next() >> 11) * (1.0 / 9007199254740992.0);
    int a = policy_choose(logits, g_nactions, u, g_ctl->greedy, &logp);
    RolloutRec *r = next_rec();
    r->msg = m; r->action = a; r->logp = logp; r->weights_version = g_ctl->weights_version;
    g_ctl->steps_left--;
    return a;
}
static int read_action(void) {
    for (;;) {
        ActMsg a;
        if (!read_full(opt.fd_in, &a, sizeof a)) _exit(72);
        if (a.magic != PROTO_MAGIC) FAIL("bad action magic %#x", a.magic);
        if (a.seq != g_seq) continue;  // stale answer to an aborted episode
        if (a.action < 0 || a.action >= g_nactions) FAIL("action %d out of range", a.action);
        return a.action;
    }
}

// ---------------------------------------------------------------- menus
#ifndef DIK_LCONTROL
#define DIK_LCONTROL 0x1D
#endif
static void tap(int dik) { if (g_frame % 8 < 2) g_keys[dik] = 0x80; }
static void navigate(int scene, uint32_t owner) {
    if (scene == SCENE_TITLE && owner) {
        // Title items: 0 Story, 1 Arcade, 3 VS COM.
        int item = opt.story_stage ? 0 : opt.mode == MODE_ARCADE_RUN ? 1 : 3;
        if (RD8(owner + TITLE_MENU_INDEX) != item) tap(DIK_DOWN); else tap(DIK_A);
    } else if (scene == SCENE_CHARACTER_SELECT && owner && opt.story_stage) {
        // Story: choose the character, open the start-stage subselection with the
        // Pause key, move to the stage and confirm; then confirm the rest.
        int s0 = RD8(owner + SELECT_PLAYER_STATE), c0 = RD8(owner + SELECT_CHOSEN);
        int open = RD8(owner + SELECT_OPTIONS_OPEN), cursor = RD8(owner + SELECT_OPTIONS_CURSOR);
        // The start-stage menu only offers stages already reached on this save.
        // --story-unlock makes the save look as if P1 had reached stage 7 at this
        // difficulty; it exists to start training episodes at later stages.
        volatile int8_t *highest = (volatile int8_t *)(uintptr_t)progress_highest_story_stage(opt.character, opt.difficulty);
        if (opt.story_unlock && *highest < 7) { logf_("story unlock: highest stage %d -> 7", *highest); *highest = 7; }
        if (opt.story_stage > 1 && *highest < opt.story_stage) FAIL("stage %d is not selectable on this save (highest %d); use --story-unlock", opt.story_stage, *highest);
        if (s0 == 0 && c0 != opt.character) tap(DIK_RIGHT);
        else if (s0 == 0 && !open && opt.story_stage > 1) tap(DIK_PAUSE);
        else if (s0 == 0 && open && cursor != opt.story_stage - 1) tap(DIK_DOWN);
        else tap(DIK_A);
        if (g_frame % 120 == 0 && opt.verbose) {
            uint32_t gp = 0x006718F8u;  // GameProgress (src/engine/GameProgress.hpp)
            int sf = RD8(gp + 0x16AC4), sd = RD8(gp + 0x16AC5);
            logf_("select: state %d char %d options %d cursor %d | progress selection %d/%d highest %d (Sakuya L %d)", s0, c0, open,
                  cursor, sf, sd, sf >= 0 && sd >= 0 ? RD8(gp + sf * 0x17F0 + sd * 0x5FC + 0x556) : -1,
                  RD8(gp + 2 * 0x17F0 + 3 * 0x5FC + 0x556));
        }
    } else if (scene == SCENE_CHARACTER_SELECT && owner) {
        int s0 = RD8(owner + SELECT_PLAYER_STATE), s1 = RD8(owner + SELECT_PLAYER_STATE + 1);
        int c0 = RD8(owner + SELECT_CHOSEN), c1 = RD8(owner + SELECT_CHOSEN + 1);
        // VS COM: once P1 has confirmed (state >= 4) its keys drive the CPU's cursor.
        if (s0 == 0 && c0 != opt.character) tap(DIK_RIGHT);
        else if (s0 < 4) tap(DIK_A);
        else if (s1 == 0 && c1 != opt.opponent) tap(DIK_RIGHT);
        else tap(DIK_A);
    } else {
        tap(DIK_A);  // logo, opening, loading, Story dialogue
    }
}

// ---------------------------------------------------------------- zygote
static uint32_t mix32(uint32_t a, uint32_t b, uint32_t c) {
    uint64_t z = ((uint64_t)a << 32 | b) ^ ((uint64_t)c * 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return (uint32_t)(z ^ (z >> 31));
}
static void check_setup(void) {
    if (opt.story_stage) {
        if (RD8(G_COMBAT_MODE) != MODE_STORY) FAIL("combat mode %d, expected Story", RD8(G_COMBAT_MODE));
        if (RD8(G_STAGE) != opt.story_stage) FAIL("Story stage %d, expected %d", RD8(G_STAGE), opt.story_stage);
        opt.opponent = RD8(G_PLAYER_ID + 1);  // the stage's boss
    } else {
        if (RD8(G_COMBAT_MODE) != MODE_DUEL_CPU) FAIL("combat mode %d, expected VS COM", RD8(G_COMBAT_MODE));
        if (RD8(G_PLAYER_ID + 1) != opt.opponent) FAIL("opponent %d, expected %d", RD8(G_PLAYER_ID + 1), opt.opponent);
    }
    if (RD8(G_DIFFICULTY) != opt.difficulty) FAIL("difficulty %d, expected %d (config.ini byte 86)", RD8(G_DIFFICULTY), opt.difficulty);
    if (RD8(G_PLAYER_ID) != opt.character) FAIL("P1 character %d, expected %d", RD8(G_PLAYER_ID), opt.character);
    if (RD8(fighter(0) + F_CPU) != 0 || RD8(fighter(1) + F_CPU) == 0) FAIL("unexpected control assignment");
}
static void selftest_child(int index);
static void write_obs_names(void);
// Returns only in a forked episode child.
static void become_zygote(void) {
    check_setup();
    logf_("match start at frame %llu: %d vs %d, difficulty %d, spell cards %d/%d, arena %d, boot rand %#x",
          (unsigned long long)g_frame, RD8(G_PLAYER_ID), RD8(G_PLAYER_ID + 1), RD8(G_DIFFICULTY), RD8(G_SPELL_FIRST),
          RD8(G_SPELL_SECOND), RD8(G_STAGE_SELECTION), crt_holdrand_ptr() ? *crt_holdrand_ptr() : 0);
    if (opt.story_stage)
        logf_("story stage %d: P1 hp %d rounds %d | boss %d hp %d rounds %d (of %d)", RD8(G_STAGE), RD16(fighter(0) + F_HEALTH),
              RD8(fighter(0) + F_ROUNDS), RD8(G_PLAYER_ID + 1), RD16(fighter(1) + F_HEALTH), RD8(fighter(1) + F_ROUNDS),
              RD8(fighter(1) + F_ROUNDS + 1));
    if (opt.mode == MODE_SELFTEST) {
        int pass = 0, fail = 0;
        for (int i = 0; i < g_nactions; i++) {
            pid_t pid = fork();
            if (pid == 0) { selftest_child(i); return; }
            int st;
            waitpid(pid, &st, 0);
            if (WIFEXITED(st) && WEXITSTATUS(st) == 0) pass++; else fail++;
        }
        fprintf(stderr, "selftest: %d passed, %d failed\n", pass, fail);
        _exit(fail ? 1 : 0);
    }
    if (opt.mode == MODE_DEMO) {
        for (int i = 0; i < opt.demo; i++) {
            pid_t pid = fork();
            if (pid == 0) {
                memset(&ep, 0, sizeof ep);
                ep.episode = i;
                ep.seed = mix32(opt.seed, opt.worker, i);
                if (crt_holdrand_ptr()) *crt_holdrand_ptr() = ep.seed;
                g_rng[0] = ((uint64_t)mix32(opt.seed ^ 0x5a5a5a5au, opt.worker, i) << 32) | mix32(i, opt.seed, 77);
                g_rng[1] = ((uint64_t)mix32(opt.worker, i, opt.seed) << 32) | 0x9e3779b9u;
                const char *err = "";
                if (policy_load(&g_policy, opt.demo_weights, &err)) FAIL("%s: %s", opt.demo_weights, err);
                return;
            }
            int st;
            waitpid(pid, &st, 0);
            if (!(WIFEXITED(st) && WEXITSTATUS(st) == 0)) logf_("demo episode %d failed (status %#x)", i, st);
        }
        _exit(0);
    }
    write_obs_names();
    EnvMsg hello;
    msg_init(&hello, MSG_HELLO);
    build_obs(hello.obs, 0);
    write_full(opt.fd_out, &hello, sizeof hello);
    prctl(PR_SET_PDEATHSIG, SIGKILL);
    for (uint32_t e = 0;; e++) {
        // Drop answers that may still be queued for an episode that died.
        int fl = fcntl(opt.fd_in, F_GETFL);
        fcntl(opt.fd_in, F_SETFL, fl | O_NONBLOCK);
        char junk[256];
        while (read(opt.fd_in, junk, sizeof junk) > 0) {}
        fcntl(opt.fd_in, F_SETFL, fl);
        pid_t pid = fork();
        if (pid < 0) FAIL("fork: %s", strerror(errno));
        if (pid == 0) {
            prctl(PR_SET_PDEATHSIG, SIGKILL);
            memset(&ep, 0, sizeof ep);
            ep.episode = e;
            ep.seed = mix32(opt.seed, opt.worker, e);
            if (crt_holdrand_ptr()) *crt_holdrand_ptr() = ep.seed;
            g_rng[0] = ((uint64_t)mix32(opt.seed ^ 0x5a5a5a5au, opt.worker, e) << 32) | mix32(e, opt.seed, 77);
            g_rng[1] = ((uint64_t)mix32(opt.worker, e, opt.seed) << 32) | 0x9e3779b9u;
            g_seq += 1000000u * (e + 1);  // keep seq unique across episodes
            return;
        }
        int st;
        waitpid(pid, &st, 0);
        if (!(WIFEXITED(st) && WEXITSTATUS(st) == 0)) {
            logf_("episode %u died (status %#x); reporting an aborted episode", e, st);
            EnvMsg m;
            msg_init(&m, MSG_STEP);
            m.seq = 0xffffffffu;
            m.episode = e; m.done = 1; m.truncated = 1; m.outcome = OUTCOME_ABORT;
            if (g_ctl) rollout_end_record(&m);
            else write_full(opt.fd_out, &m, sizeof m);
        }
    }
}

// ---------------------------------------------------------------- selftest
// From the match start, run one action, then hold neutral for the rest of 70
// frames, and report the commands the game parsed and the actions P1 entered.
// The selftest child runs inside the normal frame hook.
static struct { int active, index, pos, frames, ok; int cmds[16], ncmd; int acts[24], nact; int max_obj; } st;
static void selftest_child(int index) { st.index = index; }

// ---------------------------------------------------------------- demo
static int g_demo_post;
static char g_demo_result[192];
static int g_demo_saw_name_entry, g_demo_post_frames;
static int g_member_greedy;  // the loaded bundle member plays greedily (a "<member>.greedy" file)
static int demo_decide(void) {
    float obs[OBS_DIM], logits[MAX_ACTIONS], logp;
    build_obs(obs, 0);
    policy_logits(&g_policy, obs, logits);
    double u = (rng_next() >> 11) * (1.0 / 9007199254740992.0);
    return policy_choose(logits, g_nactions, u, opt.demo_greedy || g_member_greedy, &logp);
}
static void newest_replay(char *out, size_t n) {
    out[0] = 0;
    for (int k = 999; k >= 0; k--) {
        char p[64];
        snprintf(p, sizeof p, "replay/replay%03d.rep", k);
        if (!access(p, F_OK)) { snprintf(out, n, "%s/%s", opt.game_dir, p); return; }
    }
}
// After the match: advance the victory quote, choose "save replay" in the
// post-match menu, then confirm the name entry (eight letters, then END).
static void demo_post_match(int scene, uint32_t owner, int phase) {
    if (scene == SCENE_REPLAY_NAME_ENTRY) { g_demo_saw_name_entry = 1; tap(DIK_A); return; }
    if (g_demo_saw_name_entry && scene != SCENE_REPLAY_NAME_ENTRY) {
        char path[600];
        newest_replay(path, sizeof path);
        fprintf(stderr, "demo %u: %s -> %s\n", ep.episode, g_demo_result, path[0] ? path : "(no replay written)");
        _exit(0);
    }
    if (scene == SCENE_BATTLE && owner && phase == PHASE_VICTORY_QUOTE) {
        if (RDU8(owner + BATTLE_PAUSE_MENU_OPEN)) {
            if (RD8(owner + BATTLE_PAUSE_MENU_ROW) != 2) tap(DIK_DOWN); else tap(DIK_A);
        } else {
            tap(DIK_A);
        }
        return;
    }
    if (++g_demo_post_frames > 6000) FAIL("demo: post-match navigation stuck (scene %d, phase %d)", scene, phase);
}

// ---------------------------------------------------------------- playback
// Watch the first replay in replay/ through the game's replay browser and
// report the match result, to check that a saved replay reproduces its episode.
static uint64_t g_pb_battle_frames, g_pb_idle_frames;
static int g_pb_matches, g_pb_in_match = 1;
// Follow every match of the replay (Arcade replays hold one record per
// match); stop when the game returns to the replay browser after a match.
static void playback_frame(int scene, uint32_t owner, int phase, uint32_t f0, uint32_t f1) {
    if (scene == SCENE_TITLE && owner) {
        if (RD8(owner + TITLE_MENU_INDEX) != 5) tap(DIK_DOWN); else tap(DIK_A);
        return;
    }
    if (scene == SCENE_REPLAY_BROWSER) {
        if (g_pb_matches) { fprintf(stderr, "playback: replay ended after %d matches\n", g_pb_matches); _exit(0); }
        tap(DIK_A);
        return;
    }
    if (scene == SCENE_BATTLE && owner && f0 && f1) {
        if (RD8(G_REPLAY_MODE) != 2 && RD8(G_REPLAY_MODE) != 4) FAIL("battle is not a replay playback (mode %d)", RD8(G_REPLAY_MODE));
        if (phase == PHASE_FIGHTING) g_pb_battle_frames++;
        int r0 = RD8(f0 + F_ROUNDS), r1 = RD8(f1 + F_ROUNDS);
        if (g_pb_in_match && (r0 <= 0 || r1 <= 0)) {
            g_pb_matches++;
            g_pb_in_match = 0;
            fprintf(stderr, "playback: match %d vs %d: %s, P1 hp %d rounds %d, CPU hp %d rounds %d, %llu fighting frames\n",
                    g_pb_matches, RD8(G_PLAYER_ID + 1), r1 <= 0 && r0 > 0 ? "win" : r0 <= 0 && r1 > 0 ? "loss" : "draw",
                    RD16(f0 + F_HEALTH), r0, RD16(f1 + F_HEALTH), r1, (unsigned long long)g_pb_battle_frames);
            g_pb_battle_frames = 0;
        } else if (!g_pb_in_match && r0 > 0 && r1 > 0) {
            g_pb_in_match = 1;
        }
        // A match whose record ran out of input stands still: report it instead of waiting forever.
        if (phase == PHASE_FIGHTING && g_pb_in_match && ++g_pb_idle_frames > 60000) FAIL("playback: match %d never ended", g_pb_matches + 1);
        return;
    }
    g_pb_idle_frames = 0;
    if (g_frame > 2000000) FAIL("playback did not finish");
    if (scene != SCENE_BATTLE) tap(DIK_A);
}

// ---------------------------------------------------------------- arcade
// One Arcade run per fork of a zygote taken at the title screen; each run gets
// its own CRT rand state, so the opponent order and the CPU differ per run.
// At the start of every match the policy for that opponent is loaded from
// <bundle>/policy-opp<id>.bin (or policy-default.bin). An Arcade loss ends the
// run (the game offers no continue); either way the run is saved as a replay.
static struct {
    int active, stage, match_over, done_matches, lost, saw_name_entry, post_frames, fighting;
    uint32_t match_frames;
    char log[2048];
} arc;
static void arcade_load_policy(int opponent) {
    char path[1024];
    snprintf(path, sizeof path, "%s/policy-opp%02d.bin", opt.bundle, opponent);
    if (access(path, R_OK)) snprintf(path, sizeof path, "%s/policy-default.bin", opt.bundle);
    const char *err = "";
    if (g_policy_version != 0xffffffffu) policy_free(&g_policy);
    if (policy_load(&g_policy, path, &err)) FAIL("%s: %s", path, err);
    g_policy_version = 0;
    member_frames(path);
}
static void arcade_finish(const char *status) {
    char path[600];
    newest_replay(path, sizeof path);
    fprintf(stderr, "arcade %u: %s after %d/%d matches; %s -> %s\n", ep.episode, status, arc.done_matches,
            RD8(G_ARCADE_STAGES), arc.log, path[0] ? path : "(no replay)");
    _exit(0);
}
static void arcade_frame(int scene, uint32_t owner, int phase, uint32_t f0, uint32_t f1) {
    if (scene == SCENE_REPLAY_NAME_ENTRY) { arc.saw_name_entry = 1; tap(DIK_A); return; }
    if (arc.saw_name_entry) arcade_finish(arc.lost ? "failed" : "cleared");
    int in_battle = scene == SCENE_BATTLE && owner && f0 && f1;
    if (!in_battle) {
        if (scene == SCENE_TITLE && arc.done_matches) arcade_finish(arc.lost ? "failed" : "returned");
        navigate(scene, owner);
        return;
    }
    int stage = RD8(G_STAGE);
    if (stage != arc.stage) {  // a new match was loaded
        arc.stage = stage;
        arc.match_over = 0;
        arc.match_frames = 0;
        arc.fighting = 0;
        g_ep_frames = 0;
        ep.cur = 0;
        ep.decisions = 0;
        g_last_action = -1;
        arcade_load_policy(RD8(G_PLAYER_ID + 1));
    }
    // episode_progress as in training: every frame from the match's first Fighting frame.
    if (phase == PHASE_FIGHTING) arc.fighting = 1;
    if (arc.fighting) g_ep_frames++;
    int r0 = RD8(f0 + F_ROUNDS), r1 = RD8(f1 + F_ROUNDS);
    if (!arc.match_over && (r0 <= 0 || r1 <= 0)) {
        arc.match_over = 1;
        arc.done_matches++;
        int win = r1 <= 0 && r0 > 0;
        if (!win) arc.lost = 1;
        snprintf(arc.log + strlen(arc.log), sizeof arc.log - strlen(arc.log), "%s%d:%s:%d:%u", arc.done_matches > 1 ? " " : "",
                 RD8(G_PLAYER_ID + 1), win ? "win" : "loss", RD16(f0 + F_HEALTH), arc.match_frames);
    }
    if (arc.match_over) {
        if (phase == PHASE_VICTORY_QUOTE && RDU8(owner + BATTLE_PAUSE_MENU_OPEN)) {
            if (RD8(owner + BATTLE_PAUSE_MENU_ROW) != 2) tap(DIK_DOWN); else tap(DIK_A);  // save replay
        } else if (phase == PHASE_VICTORY_QUOTE) {
            tap(DIK_A);
        }
        if (++arc.post_frames > 20000) FAIL("arcade: post-match navigation stuck");
        return;
    }
    arc.post_frames = 0;
    if (phase != PHASE_FIGHTING) { ep.cur = 0; return; }
    if (++arc.match_frames > (uint32_t)opt.max_episode_frames) {
        snprintf(arc.log + strlen(arc.log), sizeof arc.log - strlen(arc.log), "%s%d:timeout:%d:%u", arc.done_matches ? " " : "",
                 RD8(G_PLAYER_ID + 1), RD16(f0 + F_HEALTH), arc.match_frames);
        arc.done_matches++;
        arcade_finish("timeout");
    }
    int facing = RD8(f0 + A_FACING);
    if (!ep.cur || ep.pos >= ep.cur->len) {
        int a = demo_decide();
        ep.cur = &g_actions[a];
        ep.pos = 0;
        ep.decisions++;
        g_last_action = a;
    }
    emit_frame(ep.cur->f[ep.pos++], facing);
}

// ---------------------------------------------------------------- story run
// One complete Story run per fork of a zygote taken at the title screen: start
// at stage 1 (the save is not modified), play every stage with the policy for
// that stage (<bundle>/policy-stage<s>.bin, else policy-opp<id>.bin, else
// policy-default.bin), advance dialogue and result screens with A, and stop at
// the first continue prompt (a 1CC failure) or when the ending starts.
// StoryRoundRecovery (src/battle/BattleStateMachine.cpp) waits for both
// fighters' round-ready flag (+0x3CF). P1 sets it only in action 0x63, which
// it enters from a knockdown (0x60/0x61). After a double knockout the boss's
// round is resolved first and P1 gets up with 0 health; P1's own knockout is
// resolved when fighting resumes, with P1 standing, so the flag is never set
// and the game waits forever, in the retail build as well. A normal recovery
// lasts at most 160 frames. In a complete run this ends the run, so training
// episodes count it as a loss.
static uint32_t g_recovery_frames;
// P1's last action changes, logged when the softlock is detected.
static struct { uint32_t frame; int16_t p1, p2, hp, p2hp; } g_act_ring[32];
static unsigned g_act_n;
static void track_actions(uint32_t f0, uint32_t f1) {
    int16_t a = RD16(f0 + A_ACTION);
    if (g_act_n && g_act_ring[(g_act_n - 1) % 32].p1 == a) return;
    g_act_ring[g_act_n % 32].frame = (uint32_t)g_frame;
    g_act_ring[g_act_n % 32].p1 = a;
    g_act_ring[g_act_n % 32].p2 = RD16(f1 + A_ACTION);
    g_act_ring[g_act_n % 32].hp = RD16(f0 + F_HEALTH);
    g_act_ring[g_act_n % 32].p2hp = RD16(f1 + F_HEALTH);
    g_act_n++;
}
static int story_stalled(int phase) {
    if (phase != PHASE_STORY_ROUND_RECOVERY) { g_recovery_frames = 0; return 0; }
    if (++g_recovery_frames != 601) return g_recovery_frames > 601;
    char buf[1024] = "";
    for (unsigned k = g_act_n > 32 ? g_act_n - 32 : 0; k < g_act_n; k++)
        snprintf(buf + strlen(buf), sizeof buf - strlen(buf), " %u:%d/%d/%d/%d", g_act_ring[k % 32].frame,
                 g_act_ring[k % 32].p1, g_act_ring[k % 32].p2, g_act_ring[k % 32].hp, g_act_ring[k % 32].p2hp);
    logf_("StoryRoundRecovery softlock; P1 action changes (frame:P1 action/boss action/P1 hp/boss hp):%s", buf);
    return 1;
}

static struct {
    int active, stage, stage_over, stages_cleared, lost, ending_frames, saw_name_entry;
    uint32_t stage_frames, battle_frames;
    int lives_at_start, hp_at_start, stock_at_start;
    char log[2048];
} sr;
// The bundle's policy for a boss round: policy-stageSS-rRR.bin (stage and
// boss rounds left), else the stage's, the opponent's, or the default one.
// Reloaded only when the file changes, so a stage policy plays on across
// rounds without a per-round member.
static char g_story_policy_path[1024];
// `version` marks what g_policy holds: 0 in Story runs; in a training warm-up
// (--warmup-bundle) a value no rollout uses, so rollouts load their own.
static void bundle_load_policy(const char *dir, uint32_t version, int stage, int opponent, int boss_rounds) {
    char path[1024];
    snprintf(path, sizeof path, "%s/policy-stage%02d-r%02d.bin", dir, stage, boss_rounds);
    if (access(path, R_OK)) snprintf(path, sizeof path, "%s/policy-stage%02d.bin", dir, stage);
    if (access(path, R_OK)) snprintf(path, sizeof path, "%s/policy-opp%02d.bin", dir, opponent);
    if (access(path, R_OK)) snprintf(path, sizeof path, "%s/policy-default.bin", dir);
    if (!strcmp(path, g_story_policy_path)) return;
    const char *err = "";
    if (g_policy_version != 0xffffffffu) policy_free(&g_policy);
    if (policy_load(&g_policy, path, &err)) FAIL("%s: %s", path, err);
    g_policy_version = version;
    member_frames(path);
    g_ep_frames = 0;  // episode_progress restarts with each member, as its training episodes did
    snprintf(g_story_policy_path, sizeof g_story_policy_path, "%s", path);
    char marker[1100];
    snprintf(marker, sizeof marker, "%s.greedy", path);
    g_member_greedy = !access(marker, F_OK);
    logf_("story stage %d, boss rounds %d: policy %s%s", stage, boss_rounds, strrchr(path, '/') + 1,
          g_member_greedy ? " (greedy)" : "");
}
static void story_load_policy(int stage, int opponent, int boss_rounds) {
    bundle_load_policy(opt.bundle, 0, stage, opponent, boss_rounds);
}
static int g_story_scene, g_story_phase;  // where the run stood when it ended (diagnostics)
static void story_finish(const char *status) {
    logf_("story run %u ends: %s at scene %d phase %d stage %d", ep.episode, status, g_story_scene, g_story_phase,
          RD8(G_STAGE));
    char rep[600] = "";
    if (opt.story_save_replay) newest_replay(rep, sizeof rep);
    fprintf(stderr, "story %u: %s after %d/7 stages; %s%s%s\n", ep.episode, status, sr.stages_cleared, sr.log,
            rep[0] ? " -> " : "", rep);
    _exit(0);
}
static void story_run_frame(int scene, uint32_t owner, int phase, uint32_t f0, uint32_t f1) {
    if (sr.stages_cleared >= 8 - opt.story_stage && opt.story_save_replay && opt.story_stage == 1) {
        // A 1CC (no continue used) offers to save the run's replay after the
        // staff roll: score name entry (if the score ranks), then replay name
        // entry; A advances every screen and fills both names.
        if (scene == SCENE_REPLAY_NAME_ENTRY) sr.saw_name_entry = 1;
        else if (sr.saw_name_entry) story_finish("cleared");
        if (++sr.ending_frames > 400000) story_finish("cleared (no replay saved)");
        if (scene != SCENE_BATTLE || phase != PHASE_FIGHTING) { tap(DIK_A); return; }
    } else if (sr.stages_cleared >= 8 - opt.story_stage &&
               (scene == SCENE_BATTLE_ENDING || scene == SCENE_CREDITS || ++sr.ending_frames > 30000))
        story_finish("cleared");
    g_story_scene = scene; g_story_phase = phase;
    int in_battle = scene == SCENE_BATTLE && owner && f0 && f1;
    if (!in_battle) { navigate(scene, owner); return; }
    int stage = RD8(G_STAGE);
    if (stage != sr.stage) {  // a new stage was loaded
        sr.stage = stage;
        sr.stage_over = 0;
        sr.stage_frames = 0;
        sr.battle_frames = 0;
        sr.lives_at_start = RD8(f0 + F_ROUNDS);
        sr.hp_at_start = RD16(f0 + F_HEALTH);
        sr.stock_at_start = RD8(G_STORY_STOCK);
        g_story_policy_path[0] = 0;  // reload at the first Fighting frame: progress restarts per stage
        ep.cur = 0;
        ep.decisions = 0;
        g_last_action = -1;
    }
    int r0 = RD8(f0 + F_ROUNDS), r1 = RD8(f1 + F_ROUNDS);
    if (g_story_policy_path[0]) g_ep_frames++;  // every frame once the stage's member plays
    if (opt.trace_damage && phase == PHASE_FIGHTING) trace_damage(f0, f1);
    if (stage >= 1 && stage <= 7 && phase == PHASE_FIGHTING) story_load_policy(stage, RD8(G_PLAYER_ID + 1), r1);
    if (!sr.stage_over && (r0 <= 0 || r1 <= 0 || phase == PHASE_STORY_CONTINUE_PROMPT)) {
        sr.stage_over = 1;
        int win = r1 <= 0 && r0 > 0;
        // stage:boss:result:P1 hp at end:frames:P1 hp at start:P1 rounds at start:P1 rounds at end:
        // stock at start:stock at end:boss rounds left at end
        snprintf(sr.log + strlen(sr.log), sizeof sr.log - strlen(sr.log), "%s%d:%d:%s:%d:%u:%d:%d:%d:%d:%d:%d",
                 sr.stages_cleared ? " " : "", stage, RD8(G_PLAYER_ID + 1), win ? "clear" : "fail", RD16(f0 + F_HEALTH),
                 sr.stage_frames, sr.hp_at_start, sr.lives_at_start, r0, sr.stock_at_start, RD8(G_STORY_STOCK), r1);
        if (!win) story_finish("failed");
        sr.stages_cleared++;
        // A run from the start-stage menu shows a prompt (phase 12, like the
        // continue prompt) after its last stage instead of the ending: it is
        // cleared once its stages are won.
        if (opt.story_stage > 1 && sr.stages_cleared >= 8 - opt.story_stage) story_finish("cleared");
    }
    // Safety net over every battle frame of the stage, not only Fighting ones,
    // and the known softlock (see story_stalled): either ends the run.
    if (++sr.battle_frames > 3u * (uint32_t)opt.max_episode_frames || story_stalled(phase)) {
        snprintf(sr.log + strlen(sr.log), sizeof sr.log - strlen(sr.log), "%s%d:%d:stuck:%d:%u:%d:%d:%d:%d:%d:%d",
                 sr.stages_cleared ? " " : "", stage, RD8(G_PLAYER_ID + 1), RD16(f0 + F_HEALTH), sr.stage_frames,
                 sr.hp_at_start, sr.lives_at_start, r0, sr.stock_at_start, RD8(G_STORY_STOCK), r1);
        story_finish("stuck");
    }
    if (sr.stage_over || phase != PHASE_FIGHTING) {
        if (phase == PHASE_STORY_CONTINUE_PROMPT) story_finish("failed");
        ep.cur = 0;
        // Dialogue: hold Ctrl, which lets the game advance it one step per frame
        // (FighterActionProcess: g_InputCanCancel). A replay does not record
        // dialogue input and its playback advances dialogue the same way, so
        // the run and its playback spend the same frames there; with A taps
        // the stage 6 intro ran 115 frames longer than in playback, which
        // turned Yukari's orbiting card (its angle grows every frame) and
        // desynchronized the replay. Other screens get no input, as in training.
        if (phase == PHASE_STORY_DIALOGUE) g_keys[DIK_LCONTROL] = 0x80;
        return;
    }
    if (++sr.stage_frames > (uint32_t)opt.max_episode_frames) {
        snprintf(sr.log + strlen(sr.log), sizeof sr.log - strlen(sr.log), "%s%d:%d:timeout:%d:%u:%d:%d:%d:%d:%d:%d",
                 sr.stages_cleared ? " " : "", stage, RD8(G_PLAYER_ID + 1), RD16(f0 + F_HEALTH), sr.stage_frames,
                 sr.hp_at_start, sr.lives_at_start, r0, sr.stock_at_start, RD8(G_STORY_STOCK), r1);
        story_finish("timeout");
    }
    int facing = RD8(f0 + A_FACING);
    if (!ep.cur || ep.pos >= ep.cur->len) {
        int a = demo_decide();
        ep.cur = &g_actions[a];
        ep.pos = 0;
        ep.decisions++;
        g_last_action = a;
    }
    // Diagnostic (TH075_TEST_DODGE=ACTION, e.g. 66 or hj9): when Suika's drop
    // (action 741) starts, or once she is below TH075_TEST_DODGE_Y pixels
    // (default 500), play that action toward the screen centre once.
    static const char *dodge = (const char *)1;
    static int dodge_fwd = -1, dodge_back = -1, dodging;
    static float dodge_y = 500.0f;
    if (dodge == (const char *)1) {
        if (getenv("TH075_TEST_DODGE_Y")) dodge_y = atof(getenv("TH075_TEST_DODGE_Y"));
        dodge = getenv("TH075_TEST_DODGE");
        if (dodge) {
            char back[16];
            snprintf(back, sizeof back, "%s", dodge);
            for (char *c = back; *c; c++) if (*c == '6') *c = '4'; else if (*c == '9') *c = '7';
            for (int i = 0; i < g_nactions; i++) {
                if (!strcmp(g_actions[i].name, dodge)) dodge_fwd = i;
                if (!strcmp(g_actions[i].name, back)) dodge_back = i;
            }
            if (dodge_back < 0) dodge_back = dodge_fwd;  // no mirrored action (e.g. 623A): play it as is
            if (dodge_fwd < 0) FAIL("TH075_TEST_DODGE: no action %s", dodge);
        }
    }
    if (dodge) {
        // TH075_TEST_DODGE_Y above 1000 means during her rise (action 740), before the drop.
        int act = dodge_y > 1000.0f ? 740 : 741;
        int drop = RD16(f1 + A_ACTION) == act && (act == 740 || RD16(f1 + A_ANIM_STAGE) == 0) &&
                   (act == 740 ? RDF(f1 + A_Y) >= dodge_y && RDF(f1 + A_Y) < dodge_y + 100.0f
                               : RDF(f1 + A_Y) < dodge_y && RDF(f1 + A_Y) > dodge_y - 100.0f);
        if (drop && !dodging) {
            int a = (640.0f - RDF(f0 + A_X)) * facing > 0 ? dodge_fwd : dodge_back;
            ep.cur = &g_actions[a];
            ep.pos = 0;
            logf_("test dodge: %s at P1 x %.0f action %d", g_actions[a].name, RDF(f0 + A_X), RD16(f0 + A_ACTION));
        } else if (!drop && getenv("TH075_TEST_IDLE") && RD16(f1 + A_ACTION) == 740 && ep.pos == 0 &&
                   RDF(f1 + A_Y) > 2000.0f) {
            // TH075_TEST_IDLE: stand still during her rise (from 2,000 px up) until the scripted move.
            ep.cur = &g_actions[0];
        }
        dodging = drop;
    }
    emit_frame(ep.cur->f[ep.pos++], facing);
}

// ---------------------------------------------------------------- mid-stage starts
// --story-round R: episodes start when the boss has R rounds left, in a state
// reached by actual play. From the stage start, attempts are forked with their
// own rand state; each plays the stage with the warm-up policy until the boss
// is down to R rounds, and the first attempt that gets there becomes the
// episode zygote (its parent only waits). An attempt that loses first is
// discarded.
static int g_warm_active, g_warm_attempt, g_warm_done, g_waited;
#define WARMUP_POLICY_VERSION 0xfffffff0u  // not a rollout version: rollouts reload theirs
static void warmup_begin(void) {
    if (opt.warmup_bundle) {
        g_story_policy_path[0] = 0;  // the bundle's members load at the first Fighting frame
    } else {
        const char *err = "";
        if (policy_load(&g_policy, opt.warmup, &err)) FAIL("%s: %s", opt.warmup, err);
        g_policy_version = WARMUP_POLICY_VERSION;
    }
    prctl(PR_SET_PDEATHSIG, SIGKILL);
    for (g_warm_attempt = 0; g_warm_attempt < 500; g_warm_attempt++) {
        pid_t pid = fork();
        if (pid == 0) {
            prctl(PR_SET_PDEATHSIG, SIGKILL);  // die with the worker even before serving episodes
            uint32_t seed = mix32(opt.seed ^ 0x77617272u, opt.worker, g_warm_attempt);
            if (crt_holdrand_ptr()) *crt_holdrand_ptr() = seed;
            g_rng[0] = ((uint64_t)seed << 32) | mix32(seed, 1, 2);
            g_rng[1] = ((uint64_t)mix32(seed, 3, 4) << 32) | 0x9e3779b9u;
            g_warm_active = 1;
            return;
        }
        int st;
        waitpid(pid, &st, 0);  // a successful attempt never exits: it serves episodes
        if (WIFEXITED(st) && WEXITSTATUS(st) == 75) continue;  // lost before the round
        _exit(WIFEXITED(st) ? WEXITSTATUS(st) : 70);
    }
    FAIL("no warm-up attempt reached boss round %d", opt.story_round);
}
// Returns 1 while the warm-up is still playing this frame.
static int warmup_frame(int phase, uint32_t f0, uint32_t f1) {
    int r0 = RD8(f0 + F_ROUNDS), r1 = RD8(f1 + F_ROUNDS);
    if (r0 <= 0 || phase == PHASE_STORY_CONTINUE_PROMPT) _exit(75);
    if (opt.warmup_bundle && g_story_policy_path[0]) g_ep_frames++;  // as in Story runs: since the member took over
    if (story_stalled(phase)) {
        logf_("warm-up attempt %d stalled in StoryRoundRecovery (P1 rounds %d, boss rounds %d)", g_warm_attempt, r0, r1);
        _exit(75);
    }
    // With --story-refill the warm-up also refills P1 whenever the boss loses
    // a round, so that rounds behind several hard cards can be reached; the
    // boss's state is still the one reached by play.
    static int warm_r1 = -1;
    if (opt.story_refill && phase == PHASE_FIGHTING) {
        if (warm_r1 >= 0 && r1 < warm_r1) {
            *(volatile int16_t *)(uintptr_t)(f0 + F_HEALTH) = 10000;
            *(volatile int16_t *)(uintptr_t)(f0 + F_RECOVERABLE) = 10000;
            *(volatile int8_t *)(uintptr_t)(f0 + F_ROUNDS) = 2;
        }
        warm_r1 = r1;
    }
    if (r1 <= opt.story_round && phase == PHASE_FIGHTING) {
        logf_("warm-up attempt %d reached boss round %d at frame %llu: P1 hp %d rounds %d stock %d", g_warm_attempt, r1,
              (unsigned long long)g_frame, RD16(f0 + F_HEALTH), r0, RD8(G_STORY_STOCK));
        if (opt.story_refill) {
            // Training-only: the warm-up usually arrives with P1 nearly beaten,
            // which leaves little to learn from. Give P1 the health and rounds
            // of a player who cleared the earlier rounds without loss; the boss,
            // positions, stock and rand state stay as reached.
            *(volatile int16_t *)(uintptr_t)(f0 + F_HEALTH) = 10000;
            *(volatile int16_t *)(uintptr_t)(f0 + F_RECOVERABLE) = 10000;
            *(volatile int8_t *)(uintptr_t)(f0 + F_ROUNDS) = 2;
            logf_("story refill: P1 hp 10000 rounds 2 stock %d", RD8(G_STORY_STOCK));
        }
        if (opt.story_boss_hp > 0) {
            // Training-only: start the round's later phases (boss cards change
            // with the boss's health) without dealing the damage first.
            *(volatile int16_t *)(uintptr_t)(f1 + F_HEALTH) = (int16_t)opt.story_boss_hp;
            *(volatile int16_t *)(uintptr_t)(f1 + F_RECOVERABLE) = (int16_t)opt.story_boss_hp;
            logf_("story boss hp: %d", opt.story_boss_hp);
        }
        g_warm_active = 0;
        g_warm_done = 1;
        ep.cur = 0;
        // The episode's own policy normalizes episode_progress by our cap and samples.
        g_obs_max_frames = 0;
        g_member_greedy = 0;
        g_story_policy_path[0] = 0;
        return 0;
    }
    if (phase != PHASE_FIGHTING) { ep.cur = 0; return 1; }
    if (opt.warmup_bundle)
        bundle_load_policy(opt.warmup_bundle, WARMUP_POLICY_VERSION, RD8(G_STAGE), RD8(G_PLAYER_ID + 1), r1);
    if (!ep.cur || ep.pos >= ep.cur->len) {
        int a = demo_decide();
        ep.cur = &g_actions[a];
        ep.pos = 0;
        g_last_action = a;
    }
    emit_frame(ep.cur->f[ep.pos++], RD8(f0 + A_FACING));
    return 1;
}

// ---------------------------------------------------------------- frame hook
static int g_in_episode;
static void frame_hook(void) {
    uint32_t ebp = g_winmain_ebp;
    int scene = (uint16_t)RD16(ebp + WINMAIN_SCENE_STATE) & 0xff;
    uint32_t owner = RDU32(ebp + WINMAIN_SCENE_OWNER);
    uint32_t f0 = fighter(0), f1 = fighter(1);
    int in_battle = scene == SCENE_BATTLE && owner && f0 && f1;
    int phase = in_battle ? RD8(owner + BATTLE_PHASE) : -1;
    if (in_battle) track_actions(f0, f1);
    if (opt.trace_state && in_battle) {
        // Phase changes with their frame, to compare dialogue lengths.
        static FILE *pf; static int last_phase = -2, last_st = -1; static uint64_t since;
        if (!pf) { char p[1100]; snprintf(p, sizeof p, "%s.phases", opt.trace_state); pf = fopen(p, "w"); if (pf) setvbuf(pf, 0, _IOLBF, 0); }
        int st = RD8(G_STAGE);
        if (phase != last_phase || st != last_st) {
            if (pf) fprintf(pf, "stage %d phase %d -> %d after %llu frames (mode %d)\n", last_st, last_phase, phase,
                            (unsigned long long)(g_frame - since), RD8(G_REPLAY_MODE));
            last_phase = phase; last_st = st; since = g_frame;
        }
    }
    if (opt.trace_state && in_battle && phase == PHASE_FIGHTING) {
        // Compare a run with the playback of its replay: per Fighting frame of
        // each battle, both fighters and the CRT rand state.
        static FILE *tf;
        static int last_stage = -1;
        static uint32_t n;
        if (!tf) { tf = fopen(opt.trace_state, "w"); if (tf) setvbuf(tf, 0, _IOLBF, 0); }
        int st = RD8(G_STAGE);
        if (st != last_stage) { last_stage = st; n = 0; }
        uint32_t *hr = crt_holdrand_ptr();
        // TH075_TRACE_OBJ=stage:frame:count also lists the boss's objects in that window.
        static int ow_stage = -1, ow_from, ow_n;
        if (ow_stage == -1) { const char *e = getenv("TH075_TRACE_OBJ"); ow_stage = 0; if (e) sscanf(e, "%d:%d:%d", &ow_stage, &ow_from, &ow_n); }
        if (tf && st == ow_stage && (int)n >= ow_from && (int)n < ow_from + ow_n) {
            ObjRef refs[256];
            int k = collect_objects(f1, 0, 0, 0, refs, 0, 256);
            for (int i = 0; i < k; i++) {
                uint32_t o = refs[i].obj;
                fprintf(tf, "  obj %d act %d stg %d frm %d at %.2f %.2f hit %d coll %d hits %d mult %.3f %.3f %.3f\n", i,
                        RD16(o + A_ACTION), RD16(o + A_ANIM_STAGE), RD16(o + A_ANIM_FRAME), RDF(o + A_X), RDF(o + A_Y),
                        refs[i].hit, (int)RDU32(o + 0x7C), RD16(o + 0x80), RDF(o + 0x9C), RDF(o + 0xA0), RDF(o + 0xA4));
            }
        }
        if (tf && n == 0) fprintf(tf, "  stage %d first Fighting frame at host frame %llu, boss +0xF12 %d\n", st,
                                  (unsigned long long)g_frame, RD16(f1 + 0xF12));
        if (tf) fprintf(tf, "%d %u | %d %d %.2f %.2f %d %d | %d %d %.2f %.2f %d %d | %08x\n", st, n++,
                        RD16(f0 + A_ACTION), RD16(f0 + A_ANIM_STAGE), RDF(f0 + A_X), RDF(f0 + A_Y), RD16(f0 + F_HEALTH),
                        RD8(f0 + F_ROUNDS), RD16(f1 + A_ACTION), RD16(f1 + A_ANIM_STAGE), RDF(f1 + A_X), RDF(f1 + A_Y),
                        RD16(f1 + F_HEALTH), RD8(f1 + F_ROUNDS), hr ? *hr : 0);
    }

    if (opt.mode == MODE_PLAYBACK) { playback_frame(scene, owner, phase, f0, f1); return; }
    if (opt.mode == MODE_STORY_RUN) {
        if (!sr.active) {
            if (scene != SCENE_TITLE || !owner) { if (g_frame > 20000) FAIL("no title screen"); tap(DIK_A); return; }
            prctl(PR_SET_PDEATHSIG, SIGKILL);
            for (int i = opt.run_offset; i < opt.run_offset + opt.story_run; i++) {
                pid_t pid = fork();
                if (pid == 0) {
                    memset(&ep, 0, sizeof ep);
                    ep.episode = i;
                    ep.seed = mix32(opt.seed, opt.worker, i);
                    if (crt_holdrand_ptr()) *crt_holdrand_ptr() = ep.seed;
                    g_rng[0] = ((uint64_t)mix32(opt.seed ^ 0x5a5a5a5au, opt.worker, i) << 32) | mix32(i, opt.seed, 77);
                    g_rng[1] = ((uint64_t)mix32(opt.worker, i, opt.seed) << 32) | 0x9e3779b9u;
                    sr.active = 1;
                    sr.stage = -1;
                    return;
                }
                int stt;
                waitpid(pid, &stt, 0);
                if (!(WIFEXITED(stt) && WEXITSTATUS(stt) == 0)) logf_("story run %d failed (status %#x)", i, stt);
            }
            _exit(0);
        }
        story_run_frame(scene, owner, phase, f0, f1);
        return;
    }
    if (opt.mode == MODE_ARCADE_RUN) {
        if (!arc.active) {
            if (scene != SCENE_TITLE || !owner) { if (g_frame > 20000) FAIL("no title screen"); tap(DIK_A); return; }
            prctl(PR_SET_PDEATHSIG, SIGKILL);
            for (int i = 0; i < opt.arcade; i++) {
                pid_t pid = fork();
                if (pid == 0) {
                    memset(&ep, 0, sizeof ep);
                    ep.episode = i;
                    ep.seed = mix32(opt.seed, opt.worker, i);
                    if (crt_holdrand_ptr()) *crt_holdrand_ptr() = ep.seed;
                    g_rng[0] = ((uint64_t)mix32(opt.seed ^ 0x5a5a5a5au, opt.worker, i) << 32) | mix32(i, opt.seed, 77);
                    g_rng[1] = ((uint64_t)mix32(opt.worker, i, opt.seed) << 32) | 0x9e3779b9u;
                    arc.active = 1;
                    arc.stage = -1;
                    return;
                }
                int stt;
                waitpid(pid, &stt, 0);
                if (!(WIFEXITED(stt) && WEXITSTATUS(stt) == 0)) logf_("arcade run %d failed (status %#x)", i, stt);
            }
            _exit(0);
        }
        arcade_frame(scene, owner, phase, f0, f1);
        return;
    }
    if (!g_in_episode && !st.active) {
        if (in_battle && phase == PHASE_FIGHTING && opt.story_round && !g_warm_active && !g_warm_attempt &&
            RD8(f1 + F_ROUNDS) > opt.story_round) {
            check_setup();
            warmup_begin();  // returns in an attempt
        }
        if (g_warm_active) { if (warmup_frame(phase, f0, f1)) return; }
        if (g_warm_done && opt.story_wait_action && !g_waited && in_battle) {
            // Training-only: episodes start at a chosen moment of a boss
            // pattern (e.g. Suika's rise before her drop, action 740) with P1
            // standing still (no input) since the warm-up ended. Losing the
            // run meanwhile discards the attempt like a lost warm-up.
            static uint32_t wait_frames;
            if (RD8(f0 + F_ROUNDS) <= 0 || phase == PHASE_STORY_CONTINUE_PROMPT || story_stalled(phase)) _exit(75);
            if (++wait_frames > 20000) FAIL("boss never reached action %d at height %.0f", opt.story_wait_action, opt.story_wait_y);
            if (phase != PHASE_FIGHTING || !(RD16(f1 + A_ACTION) == opt.story_wait_action && RDF(f1 + A_Y) >= opt.story_wait_y))
                return;
            g_waited = 1;
            logf_("story wait: boss action %d at height %.0f after %u frames; P1 hp %d rounds %d", RD16(f1 + A_ACTION),
                  RDF(f1 + A_Y), wait_frames, RD16(f0 + F_HEALTH), RD8(f0 + F_ROUNDS));
        }
        if (in_battle && phase == PHASE_FIGHTING) {
            if (opt.story_stage && opt.story_stock >= 0) {
                // Training-only: with no stock, losing both rounds ends the
                // episode at the continue prompt, as spending a stock costs a
                // complete run; the stock is part of the observation.
                *(volatile int8_t *)(uintptr_t)G_STORY_STOCK = (int8_t)opt.story_stock;
                logf_("story stock: %d", opt.story_stock);
            }
            become_zygote();  // returns in the child only
            if (opt.mode == MODE_SELFTEST) { st.active = 1; }
            else {
                g_in_episode = 1;
                g_ep_frames = 0;
                if (opt.story_p1_hp_max > 0) {
                    // Training-only: P1's health (and rounds) at the episode start
                    // drawn per episode, so that a card is also learned with what
                    // complete runs bring to it; the zygote's start is the same
                    // for all of a worker's episodes.
                    double u = (rng_next() >> 11) * (1.0 / 9007199254740992.0);
                    double v = (rng_next() >> 11) * (1.0 / 9007199254740992.0);
                    int hp = opt.story_p1_hp_min + (int)(u * (opt.story_p1_hp_max - opt.story_p1_hp_min + 1));
                    if (hp > opt.story_p1_hp_max) hp = opt.story_p1_hp_max;
                    int rounds = v < opt.story_p1_one_round ? 1 : 2;
                    *(volatile int16_t *)(uintptr_t)(f0 + F_HEALTH) = (int16_t)hp;
                    *(volatile int16_t *)(uintptr_t)(f0 + F_RECOVERABLE) = (int16_t)hp;
                    *(volatile int8_t *)(uintptr_t)(f0 + F_ROUNDS) = (int8_t)rounds;
                    logf_("episode %u: P1 hp %d rounds %d", ep.episode, hp, rounds);
                }
                account(f0, f1);
            }
        } else {
            if (g_frame > 20000) FAIL("menus did not reach a match within 20000 frames (scene %d)", scene);
            navigate(scene, owner);
            return;
        }
    }
    int facing = RD8(f0 + A_FACING);

    if (st.active) {
        const Action *a = &g_actions[st.index];
        if (st.frames > 0) {
            int cmd = RDU8(f0 + F_AI_COMMAND);
            if (cmd) { int k; for (k = 0; k < st.ncmd && st.cmds[k] != cmd; k++) {} if (k == st.ncmd && st.ncmd < 16) st.cmds[st.ncmd++] = cmd; }
            int act = RD16(f0 + A_ACTION);
            if (!st.nact || st.acts[st.nact - 1] != act) { if (st.nact < 24) st.acts[st.nact++] = act; }
            float tmp[OBS_DIM];
            build_obs(tmp, 0);
            if (g_obj_total > st.max_obj) st.max_obj = g_obj_total;
        }
        if (st.pos < a->len) emit_frame(a->f[st.pos++], facing);
        if (++st.frames > 70) {
            int ok = a->expect_cmd < 0;
            for (int k = 0; k < st.ncmd; k++) if (st.cmds[k] == a->expect_cmd) ok = 1;
            char cmds[128] = "", acts[256] = "";
            for (int k = 0; k < st.ncmd; k++) snprintf(cmds + strlen(cmds), sizeof cmds - strlen(cmds), "%d ", st.cmds[k]);
            for (int k = 0; k < st.nact; k++) snprintf(acts + strlen(acts), sizeof acts - strlen(acts), "%d ", st.acts[k]);
            fprintf(stderr, "%-3d %-8s expect %-4d %s | cmds: %-12s| actions: %s| objects <= %d\n", st.index, a->name,
                    a->expect_cmd, ok ? "ok  " : "FAIL", cmds, acts, st.max_obj);
            _exit(ok ? 0 : 1);
        }
        return;
    }

    if (g_demo_post) { demo_post_match(scene, owner, phase); return; }

    // Episode child.
    g_ep_frames++;
    account(f0, f1);
    if (opt.trace_damage) trace_damage(f0, f1);
    int r0 = RD8(f0 + F_ROUNDS), r1 = RD8(f1 + F_ROUNDS);
    // A per-round bundle member trains on its boss rounds only: the episode is
    // won once the boss is down to --story-end-round rounds.
    int end_round = opt.story_stage && opt.story_end_round && r1 <= opt.story_end_round && r0 > 0;
    if (r0 <= 0 || r1 <= 0 || end_round || phase == PHASE_VS_MATCH_KO) {
        int outcome = (r0 <= 0 && r1 <= 0) ? OUTCOME_DRAW : (r1 <= 0 || end_round) ? OUTCOME_WIN : r0 <= 0 ? OUTCOME_LOSS : OUTCOME_DRAW;
        if (opt.mode == MODE_DEMO) {
            snprintf(g_demo_result, sizeof g_demo_result, "%s, P1 hp %d rounds %d, CPU hp %d rounds %d, %u frames, %u decisions",
                     outcome == OUTCOME_WIN ? "win" : outcome == OUTCOME_LOSS ? "loss" : "draw", RD16(f0 + F_HEALTH), r0,
                     RD16(f1 + F_HEALTH), r1, g_ep_frames, ep.decisions);
            // Story stages have no post-match replay menu to drive: report and stop.
            if (opt.story_stage) { logf_("demo %u: %s (no replay)", ep.episode, g_demo_result); _exit(0); }
            g_demo_post = 1;
            return;
        }
        if (g_ctl) { EnvMsg m; fill_msg(&m, 1, 0, outcome); rollout_end_record(&m); }
        else send_step(1, 0, outcome);
        _exit(0);
    }
    if (story_stalled(phase)) {
        logf_("episode %u stalled in StoryRoundRecovery after %u frames (P1 rounds %d, boss rounds %d): a loss",
              ep.episode, g_ep_frames, r0, r1);
        if (opt.mode == MODE_DEMO) _exit(0);
        if (g_ctl) { EnvMsg m; fill_msg(&m, 1, 0, OUTCOME_LOSS); rollout_end_record(&m); }
        else send_step(1, 0, OUTCOME_LOSS);
        _exit(0);
    }
    if ((int)g_ep_frames >= opt.max_episode_frames) {
        if (opt.mode == MODE_DEMO) {
            fprintf(stderr, "demo %u: timeout after %u frames (P1 hp %d rounds %d, CPU hp %d rounds %d), no replay\n", ep.episode,
                    g_ep_frames, RD16(f0 + F_HEALTH), r0, RD16(f1 + F_HEALTH), r1);
            _exit(0);
        }
        if (g_ctl) { EnvMsg m; fill_msg(&m, 1, 1, OUTCOME_TIMEOUT); rollout_end_record(&m); }
        else send_step(1, 1, OUTCOME_TIMEOUT);
        _exit(0);
    }
    if (phase != PHASE_FIGHTING) { ep.cur = 0; return; }  // round transitions: neutral input
    if (!ep.cur || ep.pos >= ep.cur->len) {
        int a;
        if (opt.mode == MODE_DEMO) a = demo_decide();
        else if (g_ctl) a = rollout_decide();
        else { send_step(0, 0, OUTCOME_NONE); a = read_action(); }
        ep.cur = &g_actions[a];
        ep.pos = 0;
        ep.decisions++;
        g_last_action = a;
    }
    emit_frame(ep.cur->f[ep.pos++], facing);
}

// ---------------------------------------------------------------- describe
// The action table does not need the game; the observation names do, so the
// zygote writes them to $TH075_OBS_NAMES (one name per line) when it is set.
static void write_obs_names(void) {
    const char *path = getenv("TH075_OBS_NAMES");
    if (!path) return;
    static char names[OBS_DIM][32];
    float o[OBS_DIM];
    build_obs(o, names);
    FILE *f = fopen(path, "w");
    if (!f) FAIL("cannot write %s", path);
    for (int i = 0; i < OBS_DIM; i++) fprintf(f, "%s\n", names[i]);
    fclose(f);
}
static void describe(void) {
    printf("{\n  \"protocol_version\": %d,\n  \"obs_dim\": %d,\n  \"obs_ints\": %d,\n  \"msg_size\": %zu,\n  \"rollout_rec_size\": %zu,\n",
           PROTO_VERSION, OBS_DIM, OBS_INTS, sizeof(EnvMsg), sizeof(RolloutRec));
    printf("  \"decision_frames\": %d,\n  \"actions\": [\n", opt.decision_frames);
    for (int i = 0; i < g_nactions; i++) {
        printf("    {\"index\": %d, \"name\": \"%s\", \"expect_cmd\": %d, \"frames\": \"", i, g_actions[i].name, g_actions[i].expect_cmd);
        for (int k = 0; k < g_actions[i].len; k++) {
            int bt = g_actions[i].f[k].btn;
            printf("%s%d%s%s%s%s", k ? " " : "", g_actions[i].f[k].dir, bt & BTN_A ? "A" : "", bt & BTN_B ? "B" : "",
                   bt & BTN_C ? "C" : "", bt & BTN_D ? "D" : "");
        }
        printf("\"}%s\n", i + 1 < g_nactions ? "," : "");
    }
    printf("  ]\n}\n");
}

int main(int argc, char **argv) {
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        const char *v = i + 1 < argc ? argv[i + 1] : 0;
#define ARG(flag) (!strcmp(a, flag) && v && (i++, 1))
        if (!strcmp(a, "--describe")) opt.mode = MODE_DESCRIBE;
        else if (!strcmp(a, "--selftest")) opt.mode = MODE_SELFTEST;
        else if (!strcmp(a, "--verbose")) opt.verbose = 1;
        else if (ARG("--game")) opt.game_dir = v;
        else if (ARG("--fd-in")) opt.fd_in = atoi(v);
        else if (ARG("--fd-out")) opt.fd_out = atoi(v);
        else if (ARG("--character")) opt.character = atoi(v);
        else if (ARG("--opponent")) opt.opponent = atoi(v);
        else if (ARG("--difficulty")) opt.difficulty = atoi(v);
        else if (ARG("--decision-frames")) opt.decision_frames = atoi(v);
        else if (ARG("--max-episode-frames")) opt.max_episode_frames = atoi(v);
        else if (ARG("--seed")) opt.seed = strtoul(v, 0, 0);
        else if (ARG("--worker")) opt.worker = atoi(v);
        else if (ARG("--boot-ms")) opt.boot_ms = strtoul(v, 0, 0);
        else if (ARG("--rollout-shm")) opt.rollout_shm = v;
        else if (ARG("--rollout-cap")) opt.rollout_cap = atoi(v);
        else if (ARG("--weights-dir")) opt.weights_dir = v;
        else if (ARG("--demo")) { opt.mode = MODE_DEMO; opt.demo = atoi(v); }
        else if (ARG("--weights")) opt.demo_weights = v;
        else if (!strcmp(a, "--greedy")) opt.demo_greedy = 1;
        else if (!strcmp(a, "--playback")) opt.mode = MODE_PLAYBACK;
        else if (ARG("--arcade")) { opt.mode = MODE_ARCADE_RUN; opt.arcade = atoi(v); }
        else if (ARG("--bundle")) opt.bundle = v;
        else if (ARG("--story-stage")) opt.story_stage = atoi(v);
        else if (!strcmp(a, "--story-unlock")) opt.story_unlock = 1;
        else if (ARG("--story-run")) { opt.mode = MODE_STORY_RUN; opt.story_run = atoi(v); }
        else if (ARG("--story-round")) opt.story_round = atoi(v);
        else if (ARG("--story-end-round")) opt.story_end_round = atoi(v);
        else if (ARG("--story-wait-action")) opt.story_wait_action = atoi(v);
        else if (ARG("--story-wait-y")) opt.story_wait_y = atof(v);
        else if (ARG("--warmup-weights")) opt.warmup = v;
        else if (ARG("--warmup-bundle")) opt.warmup_bundle = v;
        else if (ARG("--story-p1-hp")) { if (sscanf(v, "%d:%d", &opt.story_p1_hp_min, &opt.story_p1_hp_max) != 2) { fprintf(stderr, "--story-p1-hp LO:HI\n"); return 2; } }
        else if (ARG("--story-p1-one-round")) opt.story_p1_one_round = (float)atof(v);
        else if (!strcmp(a, "--story-refill")) opt.story_refill = 1;
        else if (!strcmp(a, "--trace-damage")) opt.trace_damage = 1;
        else if (ARG("--story-boss-hp")) opt.story_boss_hp = atoi(v);
        else if (ARG("--story-stock")) opt.story_stock = atoi(v);
        else if (!strcmp(a, "--story-save-replay")) opt.story_save_replay = 1;
        else if (ARG("--run-offset")) opt.run_offset = atoi(v);
        else if (ARG("--trace-state")) opt.trace_state = v;
        else { fprintf(stderr, "unknown argument %s\n", a); return 2; }
#undef ARG
    }
    if (opt.decision_frames < 1 || opt.decision_frames > 8) { fprintf(stderr, "decision frames must be 1..8\n"); return 2; }
    build_actions(opt.character);
    if (opt.mode == MODE_DESCRIBE) { describe(); return 0; }
    if (!opt.game_dir) { fprintf(stderr, "--game is required\n"); return 2; }
    signal(SIGPIPE, SIG_DFL);
    if (opt.rollout_shm) {
        if (!opt.weights_dir || opt.rollout_cap < 4) { fprintf(stderr, "rollout mode needs --weights-dir and --rollout-cap\n"); return 2; }
        rollout_setup();
    }
    g_time_base = opt.boot_ms;
    if (opt.mode == MODE_SELFTEST) st.index = 0;
    if (opt.mode == MODE_DEMO && !opt.demo_weights) { fprintf(stderr, "--demo needs --weights\n"); return 2; }
    if (opt.mode == MODE_ARCADE_RUN && !opt.bundle) { fprintf(stderr, "--arcade needs --bundle\n"); return 2; }
    if (opt.mode == MODE_STORY_RUN && !opt.bundle) { fprintf(stderr, "--story-run needs --bundle\n"); return 2; }
    // Complete runs start at stage 1; with --story-stage S (and --story-unlock)
    // they start at stage S from the start-stage menu, a diagnostic that is not
    // a 1CC (the menu sets the stock to two and allows no continues).
    if (opt.mode == MODE_STORY_RUN && !opt.story_stage) opt.story_stage = 1;
    if (opt.story_round && (!opt.story_stage || !(opt.warmup || opt.warmup_bundle))) { fprintf(stderr, "--story-round needs --story-stage and --warmup-weights or --warmup-bundle\n"); return 2; }
    if (opt.story_p1_hp_max > 0 && (opt.mode != MODE_ENV || !opt.story_stage || opt.story_p1_hp_min < 1 || opt.story_p1_hp_max > 10000 ||
                                    opt.story_p1_hp_min > opt.story_p1_hp_max)) {
        fprintf(stderr, "--story-p1-hp LO:HI (1 <= LO <= HI <= 10000) is for Story training episodes\n"); return 2;
    }
    if (opt.story_end_round && (opt.mode != MODE_ENV || !opt.story_stage)) { fprintf(stderr, "--story-end-round is for Story training episodes\n"); return 2; }
    if (opt.story_wait_action && !opt.story_round) { fprintf(stderr, "--story-wait-action needs --story-round\n"); return 2; }
    runtime_set_frame_hook(frame_hook);
    if (chdir(opt.game_dir)) { perror("chdir"); return 2; }
    return runtime_run(opt.game_dir);
}
