// Host check of the start decision (instance.h): which running radio a new start replaces and which it leaves alone.
#include <assert.h>
#include <stdio.h>
#include "instance.h"

int main(void) {
    assert(!instance_foreign("one", "one 0.68"));          /* the same kind: replaced (an update) */
    assert(!instance_foreign("two", "two 0.68"));
    assert(instance_foreign("one", "two 0.68"));           /* the other kind: this start ends */
    assert(instance_foreign("two", "one 0.70\n"));
    assert(!instance_foreign("one", ""));                  /* no answer: a radio before 0.68, replaced as before */
    assert(!instance_foreign("two", ""));
    assert(!instance_foreign("one", "playing 1/3 vol 70"));   /* an answer that is no build: replaced */
    assert(!instance_foreign("one", "onex 0.68"));
    puts("ok: same kind replaced, other kind refused, unknown replaced");
    return 0;
}
