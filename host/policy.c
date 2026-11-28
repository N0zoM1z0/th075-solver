// Policy forward pass for the environment worker; see policy.h.
#include "policy.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint32_t magic, format, version;
    uint32_t obs_dim, obs_ints, n_actions, n_layers, hidden;
    uint32_t emb_action, emb_last, emb_opp, action_vocab, opp_vocab;
} PolicyHeader;

int policy_load(Policy *p, const char *path, const char **err) {
    memset(p, 0, sizeof *p);
    FILE *f = fopen(path, "rb");
    if (!f) { *err = "cannot open policy file"; return -1; }
    PolicyHeader h;
    if (fread(&h, sizeof h, 1, f) != 1 || h.magic != POLICY_MAGIC || h.format != POLICY_FORMAT) {
        fclose(f); *err = "bad policy header"; return -1;
    }
    if (h.n_layers < 1 || h.n_layers > POLICY_MAX_LAYERS || h.hidden < 1 || h.hidden > POLICY_MAX_WIDTH) {
        fclose(f); *err = "unsupported policy shape"; return -1;
    }
    p->version = h.version;
    p->obs_dim = h.obs_dim; p->obs_ints = h.obs_ints; p->n_actions = h.n_actions;
    p->n_layers = h.n_layers; p->hidden = h.hidden;
    p->emb_action = h.emb_action; p->emb_last = h.emb_last; p->emb_opp = h.emb_opp;
    p->action_vocab = h.action_vocab; p->opp_vocab = h.opp_vocab;
    int in0 = p->obs_dim - p->obs_ints + 2 * p->emb_action + p->emb_last + p->emb_opp;
    size_t n = (size_t)p->action_vocab * p->emb_action * 2 + (size_t)(p->n_actions + 1) * p->emb_last +
               (size_t)p->opp_vocab * p->emb_opp;
    for (int l = 0; l < p->n_layers; l++) {
        p->in_dim[l] = l ? p->hidden : in0;
        n += (size_t)p->in_dim[l] * p->hidden + p->hidden;
    }
    n += (size_t)p->hidden * p->n_actions + p->n_actions;
    if (in0 > POLICY_MAX_WIDTH) { fclose(f); *err = "input too wide"; return -1; }
    p->blob = malloc(n * sizeof(float));
    if (!p->blob || fread(p->blob, sizeof(float), n, f) != n) {
        fclose(f); free(p->blob); p->blob = 0; *err = "truncated policy file"; return -1;
    }
    fclose(f);
    const float *c = p->blob;
    p->e_p1 = c; c += (size_t)p->action_vocab * p->emb_action;
    p->e_p2 = c; c += (size_t)p->action_vocab * p->emb_action;
    p->e_last = c; c += (size_t)(p->n_actions + 1) * p->emb_last;
    p->e_opp = c; c += (size_t)p->opp_vocab * p->emb_opp;
    for (int l = 0; l < p->n_layers; l++) {
        p->w[l] = c; c += (size_t)p->in_dim[l] * p->hidden;
        p->b[l] = c; c += p->hidden;
    }
    p->w_pi = c; c += (size_t)p->hidden * p->n_actions;
    p->b_pi = c;
    return 0;
}

void policy_free(Policy *p) {
    free(p->blob);
    memset(p, 0, sizeof *p);
}

static int clampi(int v, int hi) { return v < 0 ? 0 : v >= hi ? hi - 1 : v; }

// y[out] = b + x[in] . W[in][out]
static void dense(const float *x, int in, const float *w, const float *b, int out, float *y) {
    memcpy(y, b, out * sizeof(float));
    for (int i = 0; i < in; i++) {
        float xi = x[i];
        if (xi == 0.0f) continue;
        const float *row = w + (size_t)i * out;
        for (int o = 0; o < out; o++) y[o] += xi * row[o];
    }
}

void policy_logits(const Policy *p, const float *obs, float *logits) {
    float a[POLICY_MAX_WIDTH], h[POLICY_MAX_WIDTH];
    int k = 0;
    for (int i = p->obs_ints; i < p->obs_dim; i++) a[k++] = obs[i];
    const float *rows[4] = {
        p->e_p1 + (size_t)clampi((int)obs[0], p->action_vocab) * p->emb_action,
        p->e_p2 + (size_t)clampi((int)obs[1], p->action_vocab) * p->emb_action,
        p->e_last + (size_t)clampi((int)obs[2], p->n_actions + 1) * p->emb_last,
        p->e_opp + (size_t)clampi((int)obs[3], p->opp_vocab) * p->emb_opp,
    };
    int widths[4] = {p->emb_action, p->emb_action, p->emb_last, p->emb_opp};
    for (int r = 0; r < 4; r++)
        for (int i = 0; i < widths[r]; i++) a[k++] = rows[r][i];
    const float *x = a;
    for (int l = 0; l < p->n_layers; l++) {
        dense(x, p->in_dim[l], p->w[l], p->b[l], p->hidden, h);
        for (int o = 0; o < p->hidden; o++) if (h[o] < 0) h[o] = 0;
        memcpy(a, h, p->hidden * sizeof(float));
        x = a;
    }
    dense(x, p->hidden, p->w_pi, p->b_pi, p->n_actions, logits);
}

int policy_choose(const float *logits, int n, double u, int greedy, float *logp) {
    float mx = logits[0];
    int best = 0;
    for (int i = 1; i < n; i++) if (logits[i] > mx) { mx = logits[i]; best = i; }
    double z = 0;
    for (int i = 0; i < n; i++) z += exp((double)logits[i] - mx);
    double logz = log(z) + mx;
    int pick = best;
    if (!greedy) {
        double t = u * z, acc = 0;
        pick = n - 1;
        for (int i = 0; i < n; i++) {
            acc += exp((double)logits[i] - mx);
            if (t < acc) { pick = i; break; }
        }
    }
    *logp = (float)(logits[pick] - logz);
    return pick;
}
