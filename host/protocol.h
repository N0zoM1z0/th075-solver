// Wire protocol between an environment worker (env.c) and the trainer.
//
// Each worker owns two pipes and first writes one HELLO EnvMsg. Two modes:
//
// Step mode (trainer-side inference): the worker writes one EnvMsg per
// decision point; the trainer answers every message whose `done` is 0 with one
// ActMsg that echoes its `seq`. A message with `done` set ends the episode and
// receives no answer; the next message starts a new episode.
//
// Rollout mode (worker-side inference, --rollout-shm): the worker samples
// actions with policy weights it loads from files, and appends one RolloutRec
// per decision point and per episode end to a shared-memory file. When the
// step budget of the current CmdMsg is spent, it appends a *pending* record
// (action -1: the next observation, used for value bootstrapping), writes a
// DoneMsg with the record count and waits for the next CmdMsg. The pending
// decision is taken again, with reward fields already consumed, as the first
// record of the next rollout.
//
// Every pipe message is smaller than PIPE_BUF, so writes are atomic. The
// trainer mirrors these layouts in th075rl/protocol.py.
#pragma once
#include <stdint.h>

#define PROTO_MAGIC 0x35373054u  // "T075"
#define PROTO_VERSION 4
// Version 3 appends 14 more object slots, a hostile-bullet density grid and
// P1's Story stock to the 279 entries of version 2, leaving every earlier
// entry in place. Version 4 keeps that observation and adds dmg_dealt_obj to
// the message header.
#define OBS_DIM 510
#define OBS_INTS 4               // obs[0..3] carry small integer ids (see env.c)

enum { MSG_HELLO = 1, MSG_STEP = 2, MSG_ROLLOUT_DONE = 3 };
enum { CMD_COLLECT = 1 };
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
    float dmg_dealt_obj;      // part of dmg_dealt hit by P1's objects (knives, projectiles), not its body
    float obs[OBS_DIM];
} EnvMsg;

typedef struct {
    uint32_t magic;
    uint32_t seq;   // seq of the EnvMsg being answered
    int32_t action; // index into the worker's action table
} ActMsg;

typedef struct {
    EnvMsg msg;
    int32_t action;           // -1 for episode-end and pending records
    float logp;               // log-probability of `action` under the worker's policy
    uint32_t weights_version;
    uint32_t reserved;
} RolloutRec;

typedef struct {
    uint32_t magic;
    uint32_t type;            // CMD_COLLECT
    uint32_t weights_version; // load <weights-dir>/policy-<version>.bin
    uint32_t steps;           // actions to take before reporting
    uint32_t greedy;          // 1: argmax actions (evaluation)
    uint32_t reserved;
} CmdMsg;

typedef struct {
    uint32_t magic;
    uint32_t type;            // MSG_ROLLOUT_DONE
    uint32_t n_records;       // records written since the CmdMsg
    uint32_t episodes_done;
} DoneMsg;
#pragma pack(pop)
