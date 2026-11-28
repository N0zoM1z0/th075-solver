// Wire protocol between an environment worker (env.c) and the trainer.
//
// Each worker owns two pipes. The worker writes one EnvMsg per decision point;
// the trainer answers every message whose `done` is 0 with one ActMsg that
// echoes its `seq`. A message with `done` set ends the episode and receives no
// answer; the next message starts a new episode. Every message is smaller than
// PIPE_BUF, so writes are atomic. The trainer mirrors this layout in
// th075rl/protocol.py and checks it against the HELLO message.
#pragma once
#include <stdint.h>

#define PROTO_MAGIC 0x35373054u  // "T075"
#define PROTO_VERSION 1
#define OBS_DIM 279
#define OBS_INTS 4               // obs[0..3] carry small integer ids (see env.c)

enum { MSG_HELLO = 1, MSG_STEP = 2 };
enum {
    OUTCOME_NONE = 0,
    OUTCOME_WIN = 1,      // the opponent lost its last round
    OUTCOME_LOSS = 2,
    OUTCOME_DRAW = 3,     // both sides lost their last round on the same frame
    OUTCOME_TIMEOUT = 4,  // max_episode_frames reached (truncated)
    OUTCOME_ABORT = 5,    // the episode process died; obs is zero
};

#pragma pack(push, 1)
typedef struct {
    uint32_t magic;
    uint16_t type;
    uint16_t version;
    uint32_t msg_size;
    uint32_t obs_dim;
    uint32_t n_actions;
    uint32_t seq;             // per-worker message counter
    uint32_t episode;         // per-worker episode counter
    uint32_t decision;        // decision index within the episode
    uint32_t episode_frames;  // battle frames since the episode started
    uint32_t episode_seed;    // CRT rand state installed at episode start
    uint8_t done;
    uint8_t truncated;
    uint8_t outcome;
    uint8_t opponent;         // opponent character id
    int8_t rounds_won;        // rounds the opponent lost during this interval
    int8_t rounds_lost;       // rounds P1 lost during this interval
    int8_t p1_rounds;         // rounds remaining now
    int8_t p2_rounds;
    int16_t p1_hp;
    int16_t p2_hp;
    float dmg_dealt;          // opponent HP lost during this interval
    float dmg_taken;          // P1 HP lost during this interval
    float spirit_drained;     // opponent spirit lost during this interval
    float spirit_lost;        // P1 spirit lost during this interval
    float obs[OBS_DIM];
} EnvMsg;

typedef struct {
    uint32_t magic;
    uint32_t seq;   // seq of the EnvMsg being answered
    int32_t action; // index into the worker's action table
} ActMsg;
#pragma pack(pop)
