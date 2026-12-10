// jsmin: arrays of objects, members by name, escapes, nested values skipped, broken text refused.
//   cc -Wall -Wextra -fsanitize=address,undefined -Isrc/player -o jsmin_test tests/jsmin_test.c && ./jsmin_test
#include <assert.h>
#include <stdio.h>
#include "jsmin.h"

int main(void) {
    static const char J[] =
        "{ \"Items\" : [ {\"Name\":\"Caf\\u00e9 \\\"Live\\\"\",\"Deep\":{\"Name\":\"inner\",\"A\":[1,[2,{\"x\":null}]]},\"Id\":\"a1\","
        "\"RunTimeTicks\":2150000000,\"On\":true},"
        " {\"Id\":\"b2\",\"Name\":\"\\ud83c\\udfb5 note\\/slash\\n\",\"On\":false} ],"
        " \"TotalRecordCount\": 7 }";
    char s[64];
    const char *items = js_get(J, "Items"), *it = js_first(items);
    assert(it && js_get_str(it, "Name", s, sizeof s) && !strcmp(s, "Caf\xc3\xa9 \"Live\""));
    assert(js_get_str(it, "Id", s, sizeof s) && !strcmp(s, "a1"));               /* after a nested object of the same member name */
    assert(js_num(js_get(it, "RunTimeTicks"), 0) == 2150000000LL && js_true(js_get(it, "On")));
    assert((it = js_next(it)) && js_get_str(it, "Name", s, sizeof s) && !strcmp(s, "\xf0\x9f\x8e\xb5 note/slash\n"));
    assert(!js_true(js_get(it, "On")) && !js_next(it));
    assert(js_num(js_get(J, "TotalRecordCount"), 0) == 7);
    assert(!js_get(J, "Name") && !js_get(J, "Missing"));                         /* only the object's own members */
    assert(js_get_str(it, "Name", s, 4) && !strcmp(s, "")); /* too small for the first sign: cut before it */
    assert(js_get_str(js_first(items), "Name", s, 5) && !strcmp(s, "Caf"));     /* é does not fit: never half a sign */
    assert(!js_get_str(js_first(items), "RunTimeTicks", s, sizeof s) && !s[0]);  /* a number is no string */

    assert(!js_first("[]") && !js_first("{}") && !js_first(NULL));
    assert(!js_skip("[1,2") && !js_skip("{\"a\":}") && !js_skip("\"open"));      /* broken text: no reading past its end */
    assert(!js_get("{\"a\":1,\"b\"", "b") && !js_get("{\"a\" 1}", "a"));
    assert(!js_str("\"\\u12", s, sizeof s));
    char deep[400];                                                             /* deeper than JS_DEPTH: refused, no stack trouble */
    memset(deep, '[', 300);
    deep[300] = 0;
    assert(!js_skip(deep));
    puts("ok");
    return 0;
}
