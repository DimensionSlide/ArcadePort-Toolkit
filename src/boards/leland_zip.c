#include "arcadeport/boards/leland.h"

#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static void set_err(char *err, size_t n, const char *fmt, ...) {
    va_list ap;
    if (!err || n == 0) return;
    va_start(ap, fmt);
    vsnprintf(err, n, fmt, ap);
    va_end(ap);
}

static uint16_t ru16(const uint8_t *p) {
    return (uint16_t)(p[0] | (p[1] << 8));
}

static uint32_t ru32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static const uint8_t *find_eocd(const uint8_t *b, size_t n) {
    size_t i;
    if (n < 22) return NULL;
    i = n - 22;
    for (;;) {
        if (b[i] == 0x50 && b[i + 1] == 0x4b && b[i + 2] == 0x05 && b[i + 3] == 0x06)
            return b + i;
        if (i == 0 || n - i > 66000) return NULL;
        i--;
    }
}

static const char *base_name(const char *s) {
    const char *b = s;
    for (; *s; s++)
        if (*s == '/' || *s == '\\') b = s + 1;
    return b;
}

static int name_ok(const leland_rom *rom, const char *base) {
    size_t n;
    if (!rom->prefix) return strcmp(rom->name, base) == 0;
    n = strlen(rom->name);
    return strncmp(base, rom->name, n) == 0;
}

static int inflate_raw(const uint8_t *src, size_t src_n, uint8_t *dst, size_t dst_n) {
    z_stream z;
    int rc;
    memset(&z, 0, sizeof z);
    if (inflateInit2(&z, -MAX_WBITS) != Z_OK) return -1;
    z.next_in = (Bytef *)src;
    z.avail_in = (uInt)src_n;
    z.next_out = dst;
    z.avail_out = (uInt)dst_n;
    rc = inflate(&z, Z_FINISH);
    inflateEnd(&z);
    return (rc == Z_STREAM_END && z.total_out == dst_n) ? 0 : -1;
}

int leland_load_zip(leland_t *board, const char *path, char *err, size_t errlen) {
    FILE *f = fopen(path, "rb");
    uint8_t *zip = NULL;
    long sz;
    const uint8_t *eocd;
    uint32_t cd_off;
    uint16_t entries, e;
    int nroms = 0, r;
    const leland_rom *roms;
    uint8_t *got = NULL;
    if (!f) {
        set_err(err, errlen, "could not open zip");
        return -1;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        set_err(err, errlen, "could not read zip");
        return -1;
    }
    sz = ftell(f);
    if (sz < 22 || sz > 64 * 1024 * 1024) {
        fclose(f);
        set_err(err, errlen, "zip size is not usable");
        return -1;
    }
    rewind(f);
    zip = (uint8_t *)malloc((size_t)sz);
    if (!zip || fread(zip, 1, (size_t)sz, f) != (size_t)sz) {
        free(zip);
        fclose(f);
        set_err(err, errlen, "could not read zip");
        return -1;
    }
    fclose(f);
    eocd = find_eocd(zip, (size_t)sz);
    if (!eocd) {
        free(zip);
        set_err(err, errlen, "zip directory is missing");
        return -1;
    }
    entries = ru16(eocd + 10);
    cd_off = ru32(eocd + 16);
    roms = leland_roms(leland_machine_id(board), &nroms);
    got = (uint8_t *)calloc((size_t)nroms, 1);
    if (!got) {
        free(zip);
        set_err(err, errlen, "out of memory");
        return -1;
    }
    for (e = 0; e < entries; e++) {
        const uint8_t *h;
        uint16_t method, flags, name_len, extra_len, comment_len;
        uint32_t comp, uncomp, local;
        char name[256];
        const char *base;
        int i;
        if ((uint64_t)cd_off + 46 > (uint64_t)sz) break;
        h = zip + cd_off;
        if (ru32(h) != 0x02014b50u) break;
        flags = ru16(h + 8);
        method = ru16(h + 10);
        comp = ru32(h + 20);
        uncomp = ru32(h + 24);
        name_len = ru16(h + 28);
        extra_len = ru16(h + 30);
        comment_len = ru16(h + 32);
        local = ru32(h + 42);
        if (name_len >= sizeof name || (uint64_t)cd_off + 46 + name_len > (uint64_t)sz) break;
        memcpy(name, h + 46, name_len);
        name[name_len] = 0;
        base = base_name(name);
        cd_off += 46u + name_len + extra_len + comment_len;
        if (flags & 1) continue;
        for (i = 0; i < nroms; i++) {
            const uint8_t *lh;
            uint16_t ln, en;
            const uint8_t *payload;
            uint8_t *raw;
            if (got[i] || !name_ok(&roms[i], base)) continue;
            if (uncomp != roms[i].size) {
                set_err(err, errlen, "%s is %u bytes, expected %u", base, uncomp, roms[i].size);
                free(got);
                free(zip);
                return -1;
            }
            if ((uint64_t)local + 30 > (uint64_t)sz) break;
            lh = zip + local;
            if (ru32(lh) != 0x04034b50u) break;
            ln = ru16(lh + 26);
            en = ru16(lh + 28);
            payload = lh + 30 + ln + en;
            if ((uint64_t)(payload - zip) + comp > (uint64_t)sz) break;
            raw = (uint8_t *)malloc(uncomp ? uncomp : 1);
            if (!raw) {
                free(got);
                free(zip);
                set_err(err, errlen, "out of memory");
                return -1;
            }
            if (method == 0) {
                if (comp != uncomp) {
                    free(raw);
                    continue;
                }
                memcpy(raw, payload, uncomp);
            } else if (method == 8) {
                if (inflate_raw(payload, comp, raw, uncomp) != 0) {
                    set_err(err, errlen, "could not inflate %s", base);
                    free(raw);
                    free(got);
                    free(zip);
                    return -1;
                }
            } else {
                set_err(err, errlen, "unsupported zip method for %s", base);
                free(raw);
                free(got);
                free(zip);
                return -1;
            }
            if (leland_load_bytes(board, roms[i].region, roms[i].offset, raw, uncomp, roms[i].odd) != 0) {
                set_err(err, errlen, "could not place %s", base);
                free(raw);
                free(got);
                free(zip);
                return -1;
            }
            free(raw);
            got[i] = 1;
        }
    }
    for (r = 0; r < nroms; r++) {
        if (!got[r]) {
            set_err(err, errlen, "zip is missing %s", roms[r].name);
            free(got);
            free(zip);
            return -1;
        }
    }
    free(got);
    free(zip);
    leland_finish_load(board);
    set_err(err, errlen, "");
    return 0;
}
