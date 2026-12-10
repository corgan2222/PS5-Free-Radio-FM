// Host check of the QR code: prints the 29 x 29 modules of each argument as rows of 0 and 1, a blank line between.
//   cc -Isrc/menu -o qr3_test tests/qr3_test.c && ./qr3_test "http://192.168.1.10:9180"
// tests/qr3_check.py compares the output with a reference encoder.
#include <stdio.h>
#include "qr3.h"

int main(int argc, char **argv) {
    static unsigned char m[QR3_SIZE][QR3_SIZE];
    char longer[QR3_MAX + 2];
    memset(longer, 'a', sizeof longer - 1);
    longer[sizeof longer - 1] = 0;
    if (qr3(longer, m) != -1) return 2;            /* one byte too many is refused */
    for (int a = 1; a < argc; a++) {
        if (qr3(argv[a], m)) return 1;
        for (int y = 0; y < QR3_SIZE; y++) {
            for (int x = 0; x < QR3_SIZE; x++) putchar('0' + m[y][x]);
            putchar('\n');
        }
        putchar('\n');
    }
    return 0;
}
