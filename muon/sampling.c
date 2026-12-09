#include <math.h>
#include <stdint.h>

enum { candidates = 64 };

// Keep a min-heap of the strongest logits. The rest of the vocabulary is never copied.
typedef struct { float logit; int token; } Choice;

int muon_sample(const float *logits, const uint32_t *mask, int count, float temperature, float top_p, double draw)
{
    Choice heap[candidates];
    int used = 0;
    int best = -1;
    for (int token = 0; token < count; ++token) {
        if (mask && !(mask[token / 32] & (UINT32_C(1) << (token % 32)))) continue;
        const float logit = logits[token];
        if (!isfinite(logit)) continue;
        if (best < 0 || logit > logits[best]) best = token;
        if (temperature <= 0 || (used == candidates && logit <= heap[0].logit)) continue;
        if (used < candidates) {
            int slot = used++;
            while (slot && heap[(slot - 1) / 2].logit > logit) {
                heap[slot] = heap[(slot - 1) / 2];
                slot = (slot - 1) / 2;
            }
            heap[slot] = (Choice){logit, token};
        } else {
            int slot = 0;
            for (int child = 1; child < used; child = 2 * slot + 1) {
                if (child + 1 < used && heap[child + 1].logit < heap[child].logit) ++child;
                if (heap[child].logit >= logit) break;
                heap[slot] = heap[child];
                slot = child;
            }
            heap[slot] = (Choice){logit, token};
        }
    }
    if (used <= 1) return best;

    double weights[candidates], total = 0;
    for (int i = 0; i < used; ++i) {
        weights[i] = exp((heap[i].logit - logits[best]) / temperature);
        total += weights[i];
    }
    const double limit = total * top_p;
    double included = 0;
    int order[candidates], retained = 0;
    do {
        int next = 0;
        for (int i = 1; i < used; ++i) if (weights[i] > weights[next]) next = i;
        order[retained++] = next;
        included += weights[next];
        weights[next] = -weights[next];
    } while (retained < used && included < limit);

    double target = draw * included;
    for (int i = 0; i < retained; ++i) {
        target += weights[order[i]];
        if (target < 0) return heap[order[i]].token;
    }
    return heap[order[retained - 1]].token;
}
