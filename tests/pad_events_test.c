// Host check of src/vip/pad_events.h: what the buttons do in the radio wheel and outside it.
//   gcc -o pad_events_test tests/pad_events_test.c && ./pad_events_test
#include <assert.h>
#include <stdio.h>
#include <sys/types.h>
#include "../src/vip/pad_events.h"
static long long now = 1000;
static uint32_t last;
static int poll_(uint32_t h, int wheel) { int e = pad_events(h, last, wheel, now); last = h; now += 50; return e; }
static int press(uint32_t h, int wheel, int polls) { int e = 0; for (int i = 0; i < polls; i++) { int x = poll_(h, wheel); if (x) { assert(!e); e = x; } } for (int i = 0; i < 10; i++) { int x = poll_(0, wheel); if (x) { assert(!e); e = x; } } return e; }
int main(void) {
    assert(press(2, 1, 8) == PAD_NEXT && press(1, 1, 8) == PAD_PREV);     /* held long: once */
    assert(press(2, 1, 1) == PAD_NEXT);                                   /* a quick tap */
    assert(!press(2, 0, 8) && !press(1, 0, 8));                           /* gas and brake while driving */
    assert(press(0x400, 1, 3) == PAD_FOLDER && press(0x80, 1, 3) == PAD_VOL_DOWN && press(0x20, 1, 3) == PAD_VOL_UP);
    assert(!press(0x80, 0, 3) && !press(0x400, 0, 3));
    assert(!press(0x2000, 0, 3) && press(0x2400, 0, 3) == PAD_NEXT && press(0x8200, 0, 3) == PAD_PREV && press(0x4400, 0, 3) == PAD_PAUSE);
    puts("pad_events: ok");
}
