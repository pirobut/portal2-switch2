// Minimal iconv for runtime/iconv.c: devkitA64's newlib is built without one.
// Unicode encodings, Latin-1 and ASCII, with the "//IGNORE" and "//TRANSLIT"
// suffixes; any other charset fails with EINVAL, as an unknown one does in
// glibc. Conversions are stateless (no BOM handling), so flush/reset are no-ops.
// Host self-test: cc -DICONV_MIN_MAIN switch2/iconv_min.c && ./a.out
#include <errno.h>
#include <iconv.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

enum { UTF8, UTF16LE, UTF16BE, UTF32LE, UTF32BE, LATIN1, ASCII };
typedef struct { int from, to, ignore, translit; } Converter;

static int has_word(const char *suffix, const char *word) {
    for (size_t n = strlen(word); *suffix; ++suffix)
        if (!strncasecmp(suffix, word, n)) return 1;
    return 0;
}
static int charset(const char *name, int *ignore, int *translit) {
    static const struct { const char *name; int id; } names[] = {
        {"UTF-8", UTF8}, {"UTF8", UTF8}, {"UTF-16LE", UTF16LE}, {"UCS-2LE", UTF16LE},
        {"UTF-16BE", UTF16BE}, {"UCS-2BE", UTF16BE}, {"UTF-32LE", UTF32LE}, {"UCS-4LE", UTF32LE},
        {"UTF-32BE", UTF32BE}, {"UCS-4BE", UTF32BE}, {"UCS-4", UTF32BE},
        {"ISO-8859-1", LATIN1}, {"ISO8859-1", LATIN1}, {"LATIN1", LATIN1},
        {"ASCII", ASCII}, {"US-ASCII", ASCII}, {"ANSI_X3.4-1968", ASCII}};
    size_t length = strcspn(name, "/");
    *ignore |= has_word(name + length, "IGNORE");
    *translit |= has_word(name + length, "TRANSLIT");
    for (size_t i = 0; i < sizeof(names) / sizeof(*names); ++i)
        if (strlen(names[i].name) == length && !strncasecmp(name, names[i].name, length)) return names[i].id;
    return -1;
}

// Next code point of [p, p + left): bytes used, 0 if incomplete, -1 if invalid.
static int decode(int cs, const unsigned char *p, size_t left, uint32_t *cp) {
    switch (cs) {
    case UTF8: {
        if (!left) return 0;
        unsigned b = p[0];
        int n; uint32_t min;
        if (b < 0x80) { *cp = b; return 1; }
        if (b >= 0xc2 && b < 0xe0) n = 2, *cp = b & 0x1f, min = 0x80;
        else if (b >= 0xe0 && b < 0xf0) n = 3, *cp = b & 0x0f, min = 0x800;
        else if (b >= 0xf0 && b < 0xf5) n = 4, *cp = b & 0x07, min = 0x10000;
        else return -1;
        for (int i = 1; i < n; ++i) {
            if ((size_t)i >= left) return 0;
            if ((p[i] & 0xc0) != 0x80) return -1;
            *cp = *cp << 6 | (p[i] & 0x3f);
        }
        if (*cp < min || *cp > 0x10ffff || (*cp >= 0xd800 && *cp < 0xe000)) return -1;
        return n;
    }
    case UTF16LE: case UTF16BE: {
        if (left < 2) return 0;
        uint32_t u = cs == UTF16LE ? (uint32_t)(p[0] | p[1] << 8) : (uint32_t)(p[0] << 8 | p[1]);
        if (u >= 0xdc00 && u < 0xe000) return -1;
        if (u < 0xd800 || u >= 0xe000) { *cp = u; return 2; }
        if (left < 4) return 0;
        uint32_t v = cs == UTF16LE ? (uint32_t)(p[2] | p[3] << 8) : (uint32_t)(p[2] << 8 | p[3]);
        if (v < 0xdc00 || v >= 0xe000) return -1;
        *cp = 0x10000 + ((u - 0xd800) << 10) + (v - 0xdc00);
        return 4;
    }
    case UTF32LE: case UTF32BE: {
        if (left < 4) return 0;
        uint32_t u = 0;
        for (int i = 0; i < 4; ++i) u |= (uint32_t)p[cs == UTF32LE ? i : 3 - i] << 8 * i;
        if (u > 0x10ffff || (u >= 0xd800 && u < 0xe000)) return -1;
        *cp = u;
        return 4;
    }
    default:
        if (!left) return 0;
        if (cs == ASCII && p[0] >= 0x80) return -1;
        *cp = p[0];
        return 1;
    }
}

// cp into [q, q + room): bytes written, 0 if no room, -1 if unrepresentable.
static int encode(int cs, uint32_t cp, unsigned char *q, size_t room) {
    switch (cs) {
    case UTF8: {
        int n = cp < 0x80 ? 1 : cp < 0x800 ? 2 : cp < 0x10000 ? 3 : 4;
        if (room < (size_t)n) return 0;
        if (n == 1) { q[0] = (unsigned char)cp; return 1; }
        for (int i = n - 1; i > 0; --i) q[i] = (unsigned char)(0x80 | (cp & 0x3f)), cp >>= 6;
        q[0] = (unsigned char)(((0xff00u >> n) & 0xff) | cp);
        return n;
    }
    case UTF16LE: case UTF16BE: {
        int n = cp >= 0x10000 ? 4 : 2;
        if (room < (size_t)n) return 0;
        uint32_t units[2] = {cp, 0};
        if (n == 4) units[0] = 0xd800 + ((cp - 0x10000) >> 10), units[1] = 0xdc00 + ((cp - 0x10000) & 0x3ff);
        for (int i = 0; i < n / 2; ++i) {
            q[2 * i + (cs == UTF16LE ? 0 : 1)] = (unsigned char)units[i];
            q[2 * i + (cs == UTF16LE ? 1 : 0)] = (unsigned char)(units[i] >> 8);
        }
        return n;
    }
    case UTF32LE: case UTF32BE:
        if (room < 4) return 0;
        for (int i = 0; i < 4; ++i) q[cs == UTF32LE ? i : 3 - i] = (unsigned char)(cp >> 8 * i);
        return 4;
    default:
        if (cp >= (cs == LATIN1 ? 0x100u : 0x80u)) return -1;
        if (!room) return 0;
        q[0] = (unsigned char)cp;
        return 1;
    }
}

iconv_t iconv_open(const char *to, const char *from) {
    Converter c = {0};
    c.from = charset(from, &c.ignore, &c.translit);
    c.to = charset(to, &c.ignore, &c.translit);
    if (c.from < 0 || c.to < 0) { errno = EINVAL; return (iconv_t)-1; }
    Converter *converter = malloc(sizeof(*converter));
    if (!converter) { errno = ENOMEM; return (iconv_t)-1; }
    *converter = c;
    return (iconv_t)converter;
}

int iconv_close(iconv_t cd) {
    free(cd);
    return 0;
}

size_t iconv(iconv_t cd, char **in, size_t *inleft, char **out, size_t *outleft) {
    const Converter *c = (const Converter *)cd;
    if (!in || !*in) return 0;
    size_t irreversible = 0;
    while (*inleft) {
        uint32_t cp;
        int used = decode(c->from, (const unsigned char *)*in, *inleft, &cp);
        if (used == 0) { errno = EINVAL; return (size_t)-1; }
        if (used < 0) {
            if (!c->ignore) { errno = EILSEQ; return (size_t)-1; }
            ++*in, --*inleft, ++irreversible;   // invalid input skipped a byte at a time
            continue;
        }
        int written = encode(c->to, cp, (unsigned char *)*out, *outleft);
        if (written < 0 && c->translit) written = encode(c->to, '?', (unsigned char *)*out, *outleft), ++irreversible;
        if (written == 0) { errno = E2BIG; return (size_t)-1; }
        if (written < 0) {
            if (!c->ignore) { errno = EILSEQ; return (size_t)-1; }
            written = 0, ++irreversible;   // unrepresentable character dropped
        }
        *in += used, *inleft -= (size_t)used;
        *out += written, *outleft -= (size_t)written;
    }
    return irreversible;
}

#ifdef ICONV_MIN_MAIN
#include <assert.h>
#include <stdio.h>
static size_t run(const char *to, const char *from, const char *src, size_t n, char *dst, size_t room, size_t *produced) {
    iconv_t cd = iconv_open(to, from);
    assert(cd != (iconv_t)-1);
    char *in = (char *)src, *out = dst;
    size_t left = n, out_left = room, r = iconv(cd, &in, &left, &out, &out_left);
    *produced = room - out_left;
    iconv_close(cd);
    return r;
}
int main(void) {
    char out[64]; size_t n;
    const char utf8[] = "a\xc3\xa9\xe2\x82\xac\xf0\x9f\x98\x80";   // a é € 😀
    assert(run("UCS-4LE", "UTF-8", utf8, 10, out, sizeof out, &n) == 0 && n == 16);
    assert(!memcmp(out, "a\0\0\0\xe9\0\0\0\xac\x20\0\0\x00\xf6\x01\0", 16));
    char back[64]; size_t m;
    assert(run("UTF-8", "UCS-4LE", out, 16, back, sizeof back, &m) == 0 && m == 10 && !memcmp(back, utf8, 10));
    assert(run("UTF-16LE", "UTF-8", utf8, 10, out, sizeof out, &n) == 0 && n == 10);
    assert(!memcmp(out + 6, "\x3d\xd8\x00\xde", 4));   // surrogate pair
    assert(run("UTF-8", "UTF-16LE", out, 10, back, sizeof back, &m) == 0 && m == 10 && !memcmp(back, utf8, 10));
    assert(run("ISO-8859-1", "UTF-8", "\xc3\xa9", 2, out, sizeof out, &n) == 0 && n == 1 && (unsigned char)out[0] == 0xe9);
    errno = 0;
    assert(run("ASCII", "UTF-8", "\xc3\xa9", 2, out, sizeof out, &n) == (size_t)-1 && errno == EILSEQ);
    assert(run("ASCII//TRANSLIT", "UTF-8", "x\xc3\xa9", 3, out, sizeof out, &n) == 1 && n == 2 && out[1] == '?');
    assert(run("UTF-8//IGNORE", "UTF-8", "a\xff" "b", 3, out, sizeof out, &n) == 1 && n == 2 && !memcmp(out, "ab", 2));
    errno = 0;
    assert(run("UTF-8", "UTF-8", "\xe2\x82", 2, out, sizeof out, &n) == (size_t)-1 && errno == EINVAL);
    errno = 0;
    assert(run("UTF-8", "UCS-4LE", out, 0, back, 0, &m) == 0);
    assert(run("UTF-16LE", "UTF-8", "ab", 2, out, 3, &n) == (size_t)-1 && errno == E2BIG && n == 2);
    assert(iconv_open("UTF-8", "SHIFT_JIS") == (iconv_t)-1 && errno == EINVAL);
    puts("iconv_min: ok");
    return 0;
}
#endif
