// Policy network evaluated inside the environment worker.
//
// The trainer (th075rl/model.py) exports the actor part of its network in the
// format read here; the worker samples actions locally so that collecting a
// rollout needs no per-step communication. Architecture (fixed for format 1):
//
//   x = [obs[OBS_INTS:], E_p1[obs0], E_p2[obs1], E_last[obs2], E_opp[obs3]]
//   h = relu(W_l h + b_l) for each hidden layer
//   logits = W_pi h + b_pi
//
// Matrices are stored input-major ([in][out]) so the forward pass is a series
// of independent axpy updates that the compiler can vectorize without
// reassociating floating-point sums.
#pragma once
#include <stdint.h>

#define POLICY_MAGIC 0x594c5043u  // "CPLY"
#define POLICY_FORMAT 1
#define POLICY_MAX_LAYERS 4
#define POLICY_MAX_WIDTH 1024

typedef struct {
    uint32_t version;
    int obs_dim, obs_ints, n_actions, n_layers, hidden;
    int emb_action, emb_last, emb_opp, action_vocab, opp_vocab;
    float *blob;  // owns every array below
    const float *e_p1, *e_p2, *e_last, *e_opp;
    const float *w[POLICY_MAX_LAYERS], *b[POLICY_MAX_LAYERS];
    int in_dim[POLICY_MAX_LAYERS];
    const float *w_pi, *b_pi;
} Policy;

// Returns 0 on success; on failure *err describes the problem.
int policy_load(Policy *p, const char *path, const char **err);
void policy_free(Policy *p);
// logits must hold n_actions floats.
void policy_logits(const Policy *p, const float *obs, float *logits);
// Sample from softmax(logits) with uniform u in [0,1), or take the argmax when
// greedy. Returns the action and stores its log-probability.
int policy_choose(const float *logits, int n, double u, int greedy, float *logp);
