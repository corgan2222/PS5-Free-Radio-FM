// Shuffle: never the current title, none of the last few while there is a choice, every title reachable.
//   cc -Isrc/player -o shuffle_test tests/shuffle_test.c && ./shuffle_test
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "shuffle.h"

int main(void) {
    int scope[40], recent[32], hit[40];
    unsigned seed = 12345;
    for (int i = 0; i < 40; i++) scope[i] = 100 + i;
    assert(shuffle_pick(scope, 0, NULL, 0, 7, &seed) == 7);
    assert(shuffle_pick(scope, 1, NULL, 0, 100, &seed) == 100);                 /* one title: that one again */
    for (int k = 0; k < 50; k++) assert(shuffle_pick(scope, 2, recent, 0, 100, &seed) == 101);
    recent[0] = 101;
    assert(shuffle_pick(scope, 2, recent, 1, 100, &seed) == 101);               /* no choice left: the recent one after all */

    /* forty titles: a run of 400 picks never repeats one of the last nine */
    int cur = 100, n = 0;
    memset(hit, 0, sizeof hit);
    for (int k = 0; k < 400; k++) {
        int to = shuffle_pick(scope, 40, recent, n, cur, &seed);
        assert(to >= 100 && to < 140 && to != cur);
        for (int r = n - 8 < 0 ? 0 : n - 8; r < n; r++) assert(recent[r] != to);
        if (n == 32) { memmove(recent, recent + 1, 31 * sizeof *recent); n--; }
        recent[n++] = cur;
        cur = to;
        hit[to - 100]++;
    }
    for (int i = 0; i < 40; i++) assert(hit[i] > 0);                            /* every title came up */
    seed = 0;
    assert(shuffle_rand(&seed) != 0);                                           /* a zero seed still runs */
    puts("ok");
    return 0;
}
