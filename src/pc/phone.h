#pragma once
#include <stddef.h>
/* For web_pc (web.h): "state" or "allow", as JSON {"here","open","step","url","qr"}. */
int phone_op(const char *op, int here, char *out, size_t cap);
int phone_ready(void);                                       /* a phone reaches the page */
int phone_rule(const wchar_t *rule, int profile, const wchar_t *exe);   /* exposed for the test */
