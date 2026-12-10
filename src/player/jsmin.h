// jsmin: just enough JSON reading for a server's answer. Works on a NUL-terminated text and never reads past the NUL;
// a value is a pointer to its first sign. Walk an array with js_first / js_next, take an object's member with js_get,
// read it with js_str, js_num or js_true. Nesting deeper than JS_DEPTH counts as broken.
#ifndef JSMIN_H
#define JSMIN_H
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#define JS_DEPTH 64

static const char *js_ws(const char *p) { while (p && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++; return p; }

/* Past the end of the string that starts at p ('"'), NULL when it never ends. */
static const char *js_skip_str(const char *p) {
    for (p++; *p; p++) {
        if (*p == '\\') { if (!*++p) return NULL; }
        else if (*p == '"') return p + 1;
    }
    return NULL;
}
static const char *js_skip_d(const char *p, int depth) {
    p = js_ws(p);
    if (!p || depth > JS_DEPTH) return NULL;
    if (*p == '"') return js_skip_str(p);
    if (*p == '{' || *p == '[') {
        char close = *p == '{' ? '}' : ']';
        p = js_ws(p + 1);
        if (*p == close) return p + 1;
        for (;;) {
            if (close == '}') {                  /* a member: its name, a colon, its value */
                if (*p != '"' || !(p = js_ws(js_skip_str(p))) || *p != ':') return NULL;
                p++;
            }
            if (!(p = js_ws(js_skip_d(p, depth + 1)))) return NULL;
            if (*p == close) return p + 1;
            if (*p != ',') return NULL;
            p = js_ws(p + 1);
        }
    }
    const char *s = p;                           /* a number, true, false or null */
    while (*p && (strchr("+-.eE", *p) || (*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'z'))) p++;
    return p > s ? p : NULL;
}
/* Past the value at p, NULL when it is broken. */
static const char *js_skip(const char *p) { return js_skip_d(p, 0); }

/* The first element of the array at p, NULL when p is no array or it is empty. */
static const char *js_first(const char *p) {
    p = js_ws(p);
    if (!p || *p != '[') return NULL;
    p = js_ws(p + 1);
    return *p && *p != ']' ? p : NULL;
}
/* The element after the one at p, NULL after the last. */
static const char *js_next(const char *p) {
    p = js_ws(js_skip(p));
    if (!p || *p != ',') return NULL;
    p = js_ws(p + 1);
    return *p && *p != ']' ? p : NULL;
}

/* Reads the string at p into out (UTF-8, at most cap - 1 bytes, always ended). Returns 1, 0 when p is no string. */
static int js_str(const char *p, char *out, size_t cap) {
    size_t o = 0;
    p = js_ws(p);
    if (!cap) return 0;
    out[0] = 0;
    if (!p || *p != '"') return 0;
    for (p++; *p && *p != '"'; p++) {
        unsigned long c = (unsigned char)*p;
        if (c == '\\') {
            p++;
            switch (*p) {
            case 'n': c = '\n'; break;
            case 't': c = '\t'; break;
            case 'r': c = '\r'; break;
            case 'b': c = '\b'; break;
            case 'f': c = '\f'; break;
            case 'u': {
                char h[5] = { 0 };
                for (int i = 0; i < 4; i++) if (!(h[i] = p[1 + i])) return 0;
                c = strtoul(h, NULL, 16);
                p += 4;
                if (c >= 0xD800 && c < 0xDC00 && p[1] == '\\' && p[2] == 'u') {   /* a surrogate pair: one sign */
                    for (int i = 0; i < 4; i++) if (!(h[i] = p[3 + i])) return 0;
                    unsigned long lo = strtoul(h, NULL, 16);
                    if (lo >= 0xDC00 && lo < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00); p += 6; }
                }
                break;
            }
            case 0: return 0;
            default: c = (unsigned char)*p;      /* \" \\ \/ */
            }
        }
        unsigned char u[4];
        int n;
        if (c < 0x80) { u[0] = (unsigned char)c; n = 1; }
        else if (c < 0x800) { u[0] = (unsigned char)(0xC0 | c >> 6); u[1] = (unsigned char)(0x80 | (c & 63)); n = 2; }
        else if (c < 0x10000) { u[0] = (unsigned char)(0xE0 | c >> 12); u[1] = (unsigned char)(0x80 | (c >> 6 & 63)); u[2] = (unsigned char)(0x80 | (c & 63)); n = 3; }
        else { u[0] = (unsigned char)(0xF0 | c >> 18); u[1] = (unsigned char)(0x80 | (c >> 12 & 63)); u[2] = (unsigned char)(0x80 | (c >> 6 & 63)); u[3] = (unsigned char)(0x80 | (c & 63)); n = 4; }
        if (o + (size_t)n >= cap) break;         /* too long: cut, but never in the middle of a sign */
        memcpy(out + o, u, (size_t)n);
        o += (size_t)n;
    }
    out[o] = 0;
    return 1;
}

/* The value of member `key` of the object at p (not of objects inside it), NULL when it has none. */
static const char *js_get(const char *p, const char *key) {
    char name[128];
    p = js_ws(p);
    if (!p || *p != '{') return NULL;
    p = js_ws(p + 1);
    while (p && *p == '"') {
        js_str(p, name, sizeof name);
        if (!(p = js_ws(js_skip_str(p))) || *p != ':') return NULL;
        p = js_ws(p + 1);
        if (!strcmp(name, key)) return p;
        if (!(p = js_ws(js_skip(p))) || *p != ',') return NULL;
        p = js_ws(p + 1);
    }
    return NULL;
}
/* Member `key` as a string, "" when it is missing or no string. Returns 1 when it was one. */
static int js_get_str(const char *obj, const char *key, char *out, size_t cap) {
    if (cap) out[0] = 0;
    return js_str(js_get(obj, key), out, cap);
}
/* The number at p, `def` when there is none. */
static long long js_num(const char *p, long long def) {
    char *e;
    p = js_ws(p);
    if (!p) return def;
    long long v = strtoll(p, &e, 10);
    return e > p ? v : def;
}
static int js_true(const char *p) { p = js_ws(p); return p && !strncmp(p, "true", 4); }
#endif
