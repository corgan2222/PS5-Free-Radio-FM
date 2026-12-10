// Shuffle: the next entry, chosen at random from a play scope.
#ifndef SHUFFLE_H
#define SHUFFLE_H

/* xorshift32; *seed must not be 0. */
static unsigned shuffle_rand(unsigned *seed) {
    unsigned x = *seed ? *seed : 2463534242u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return *seed = x;
}

/* An entry of scope[0..n) other than `cur`, and none of the newest min(8, n / 2) of recent[0..nrecent) (newest last),
   so a title does not come back soon while the scope leaves a choice. With n 1 its only entry, with n 0 `cur`. */
static int shuffle_pick(const int *scope, int n, const int *recent, int nrecent, int cur, unsigned *seed) {
    if (n <= 0) return cur;
    for (int avoid = n / 2 < 8 ? n / 2 : 8;; avoid = 0) {
        int cand = 0, pick = 0;
        if (avoid > nrecent) avoid = nrecent;
        for (int pass = 0; pass < 2; pass++) {             /* count, then take the chosen one */
            if (pass) { if (!cand) break; pick = (int)(shuffle_rand(seed) % (unsigned)cand); }
            for (int i = 0; i < n; i++) {
                int ok = scope[i] != cur;
                for (int r = nrecent - avoid; ok && r < nrecent; r++) ok = scope[i] != recent[r];
                if (!ok) continue;
                if (!pass) cand++;
                else if (!pick--) return scope[i];
            }
        }
        if (!avoid) return scope[0];
    }
}
#endif
