// Minimal .zip reader (stored or deflated entries)
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
static unsigned le16(const unsigned char *p) { return p[0] | p[1] << 8; }
static unsigned le32(const unsigned char *p) { return le16(p) | (unsigned)le16(p + 2) << 16; }

// returns a malloc'd copy of one entry, or NULL
static unsigned char *zip_get(const unsigned char *z, size_t n, const char *name, size_t *out_len) {
    if (n < 22) return NULL;
    size_t e = n - 22;
    while (le32(z + e) != 0x06054b50) { if (!e || n - e > 65600) return NULL; e--; }
    size_t c = le32(z + e + 16);
    for (unsigned i = 0; i < le16(z + e + 10); i++) {
        if (c + 46 > n || le32(z + c) != 0x02014b50) return NULL;
        unsigned method = le16(z + c + 10), nl = le16(z + c + 28);
        size_t csize = le32(z + c + 20), usize = le32(z + c + 24), local = le32(z + c + 42);
        if (c + 46 + nl <= n && nl == strlen(name) && !memcmp(z + c + 46, name, nl)) {
            if (local + 30 > n || usize > 8 << 20) return NULL;
            size_t d = local + 30 + le16(z + local + 26) + le16(z + local + 28);
            if (d + csize > n) return NULL;
            unsigned char *out = malloc(usize + 1);
            if (!out) return NULL;
            if (method == 0 && csize == usize) memcpy(out, z + d, usize);
            else {
                z_stream s = {0};
                s.next_in = (unsigned char *)z + d; s.avail_in = csize;
                s.next_out = out; s.avail_out = usize;
                if (method != 8 || inflateInit2(&s, -MAX_WBITS) != Z_OK) { free(out); return NULL; }
                int r = inflate(&s, Z_FINISH);
                inflateEnd(&s);
                if (r != Z_STREAM_END) { free(out); return NULL; }
            }
            *out_len = usize;
            return out;
        }
        c += 46 + nl + le16(z + c + 30) + le16(z + c + 32);
    }
    return NULL;
}
