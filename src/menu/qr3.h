// A QR code for a short text such as a web address: version 3 (29 x 29 modules), error correction level L, byte
// mode, mask 0. That holds up to 53 bytes, enough for "http://<IPv4 address>:<port>". One block of 55 data and 15
// error correction codewords, so no interleaving is needed.
#pragma once
#include <string.h>

#define QR3_SIZE 29
#define QR3_MAX 53

static void qr3_set(unsigned char m[QR3_SIZE][QR3_SIZE], unsigned char f[QR3_SIZE][QR3_SIZE], int x, int y, int dark) {
    if (x < 0 || y < 0 || x >= QR3_SIZE || y >= QR3_SIZE) return;
    m[y][x] = (unsigned char)dark;
    f[y][x] = 1;                                   /* a function module: no data, no mask */
}

/* Fills m[row][column] with 1 for a dark module. Returns 0, or -1 when the text is longer than QR3_MAX bytes. */
static int qr3(const char *text, unsigned char m[QR3_SIZE][QR3_SIZE]) {
    enum { DATA = 55, ECC = 15, ALL = DATA + ECC };
    unsigned char cw[ALL], f[QR3_SIZE][QR3_SIZE], gen[ECC], exp[512], log[256];
    size_t len = strlen(text);
    if (len > QR3_MAX) return -1;

    /* the data codewords: mode 0100, the length in 8 bits, the bytes, four zero bits, then filler */
    memset(cw, 0, sizeof cw);
    int bit = 0;
#define QR3_PUT(v, n) for (int k_ = (n) - 1; k_ >= 0; k_--, bit++) cw[bit >> 3] |= (unsigned char)((((v) >> k_) & 1) << (7 - (bit & 7)))
    QR3_PUT(4, 4);
    QR3_PUT((unsigned)len, 8);
    for (size_t i = 0; i < len; i++) QR3_PUT((unsigned char)text[i], 8);
    QR3_PUT(0, 4);
#undef QR3_PUT
    for (int i = (bit + 7) / 8, k = 0; i < DATA; i++, k++) cw[i] = k & 1 ? 0x11 : 0xEC;

    /* Reed-Solomon over GF(256) with x^8 + x^4 + x^3 + x^2 + 1: the remainder of the data by the generator */
    for (int i = 0, x = 1; i < 255; i++) { exp[i] = exp[i + 255] = (unsigned char)x; log[x] = (unsigned char)i; x <<= 1; if (x & 0x100) x ^= 0x11D; }
    memset(gen, 0, sizeof gen);
    gen[ECC - 1] = 1;                              /* the product of (x - 2^i), highest power left out */
    for (int i = 0, root = 1; i < ECC; i++) {
        for (int j = 0; j < ECC; j++) {
            gen[j] = gen[j] ? exp[log[gen[j]] + log[root]] : 0;
            if (j + 1 < ECC) gen[j] ^= gen[j + 1];
        }
        root = exp[log[root] + 1];
    }
    unsigned char *ecc = cw + DATA;
    for (int i = 0; i < DATA; i++) {
        unsigned char factor = cw[i] ^ ecc[0];
        memmove(ecc, ecc + 1, ECC - 1);
        ecc[ECC - 1] = 0;
        for (int j = 0; j < ECC; j++) if (factor && gen[j]) ecc[j] ^= exp[log[factor] + log[gen[j]]];
    }

    /* the fixed parts: three finders with their white border, the timing lines, one alignment mark, the format bits */
    memset(m, 0, QR3_SIZE * QR3_SIZE);
    memset(f, 0, sizeof f);
    for (int i = 0; i < QR3_SIZE; i++) { qr3_set(m, f, 6, i, i % 2 == 0); qr3_set(m, f, i, 6, i % 2 == 0); }
    static const int corner[3][2] = { { 3, 3 }, { QR3_SIZE - 4, 3 }, { 3, QR3_SIZE - 4 } };
    for (int c = 0; c < 3; c++)
        for (int dy = -4; dy <= 4; dy++)
            for (int dx = -4; dx <= 4; dx++) {
                int d = dx < 0 ? -dx : dx, e = dy < 0 ? -dy : dy, far = d > e ? d : e;
                qr3_set(m, f, corner[c][0] + dx, corner[c][1] + dy, far != 2 && far != 4);
            }
    for (int dy = -2; dy <= 2; dy++)
        for (int dx = -2; dx <= 2; dx++) {
            int d = dx < 0 ? -dx : dx, e = dy < 0 ? -dy : dy;
            qr3_set(m, f, 22 + dx, 22 + dy, (d > e ? d : e) != 1);
        }
    int fmt = 1 << 3 | 0, rem = fmt;               /* level L (01), mask 0; ten check bits behind them */
    for (int i = 0; i < 10; i++) rem = (rem << 1) ^ ((rem >> 9) * 0x537);
    int bits = (fmt << 10 | rem) ^ 0x5412;
#define QR3_BIT(i) ((bits >> (i)) & 1)
    for (int i = 0; i <= 5; i++) qr3_set(m, f, 8, i, QR3_BIT(i));
    qr3_set(m, f, 8, 7, QR3_BIT(6));
    qr3_set(m, f, 8, 8, QR3_BIT(7));
    qr3_set(m, f, 7, 8, QR3_BIT(8));
    for (int i = 9; i < 15; i++) qr3_set(m, f, 14 - i, 8, QR3_BIT(i));
    for (int i = 0; i < 8; i++) qr3_set(m, f, QR3_SIZE - 1 - i, 8, QR3_BIT(i));
    for (int i = 8; i < 15; i++) qr3_set(m, f, 8, QR3_SIZE - 15 + i, QR3_BIT(i));
#undef QR3_BIT
    qr3_set(m, f, 8, QR3_SIZE - 8, 1);

    /* the codewords in the free modules: column pairs from the right, up and down in turn; then mask 0 */
    int i = 0;
    for (int right = QR3_SIZE - 1; right >= 1; right -= 2) {
        if (right == 6) right = 5;                 /* the timing column is no data column */
        for (int vert = 0; vert < QR3_SIZE; vert++)
            for (int j = 0; j < 2; j++) {
                int x = right - j, up = ((right + 1) & 2) == 0, y = up ? QR3_SIZE - 1 - vert : vert;
                if (f[y][x]) continue;
                int dark = i < ALL * 8 ? (cw[i >> 3] >> (7 - (i & 7))) & 1 : 0;   /* the last seven modules stay empty */
                i++;
                m[y][x] = (unsigned char)(dark ^ ((x + y) % 2 == 0));
            }
    }
    return 0;
}
