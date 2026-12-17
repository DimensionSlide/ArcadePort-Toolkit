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

uint32_t leland_rom_crc(const char *name) {
    static const struct {
        const char *name;
        uint32_t crc;
    } known[] = {
        {"03-22121-04.u58t", 0xc5790988u}, {"03-22122-03.u59t", 0xae862fdcu},
        {"03-22120-01.u57t", 0xe9f0f175u}, {"03-22119-02.u56t", 0x38642f22u},
        {"03-22100-02.u3", 0x08c96a4bu}, {"03-22108-02.u4t", 0x0d72780au},
        {"03-22109-02.u5t", 0x5429ce2cu}, {"03-22110-02.u6t", 0xf97bad5cu},
        {"03-22111-01.u7t", 0xf79157a1u}, {"03-22112-01.u8t", 0x3eef38d3u},
        {"03-22116-03.u25t", 0x95bb31d3u}, {"03-22113-03.u13t", 0x71b28df6u},
        {"03-22117-03.u26t", 0x703d81ceu}, {"03-22114-03.u14t", 0xf8b31bf8u},
        {"03-22118-03.u27t", 0x806ccf8bu}, {"03-22115-03.u15t", 0xc8439a7au},
        {"03-22105-02.u93", 0x4426e367u}, {"03-22106-02.u94", 0x687dc1fcu},
        {"03-22107-02.u95", 0xcee6ee5fu}, {"03-22104-01.u92", 0x03e0497du},
        {"03-22102-01.u69", 0xc3f2e443u}, {"03-22103-02.u90", 0x2266757au},
        {"03-22101-02.u67", 0xecab0527u}, {"03-25015-01.u56t", 0x2c1a22b3u},
        {"03-25000-01.u3", 0x95abb9f1u}, {"03-25001-01.u2t", 0xc46c1627u},
        {"03-25002-01.u3t", 0x2276546fu}, {"03-25003-01.u4t", 0xaa4b5975u},
        {"03-25004-01.u5t", 0x69100b06u}, {"03-25005-01.u6t", 0xb75015b8u},
        {"03-25006-01.u7t", 0xa5af5b4fu}, {"03-25007-01.u8t", 0x0f735078u},
        {"03-25021-01.u25t", 0xf952f800u}, {"03-25018-01.u13t", 0x7beec9fcu},
        {"03-25022-01.u26t", 0x6227ea94u}, {"03-25019-01.u14t", 0x0a44331du},
        {"03-25023-01.u27t", 0xb80c5f99u}, {"03-25020-01.u15t", 0x2a1a1c3cu},
        {"03-25012-01.u93", 0xf0c1d8b0u}, {"03-25013-01.u94", 0x7460d8c0u},
        {"03-25014-01.u95", 0x081ee7a8u}, {"03-25011-01.u92", 0xf9988e28u},
        {"03-25009-01.u69", 0xfe5f8d8fu}, {"03-25010-01.u90", 0xbda2ecb1u},
        {"03-25008-01.u67", 0x38c9bf29u},
        {"03-25016-0x.u58t", 0xadbc6211u}, {"03-25017-0x.u59t", 0x296dd3b6u}, {NULL, 0}};
    int i;
    for (i = 0; known[i].name; i++)
        if (strcmp(known[i].name, name) == 0) return known[i].crc;
    return 0;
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

int leland_load_zip_mem(leland_t *board, const uint8_t *zip, size_t zip_size, char *err, size_t errlen) {
    long sz = (long)zip_size;
    const uint8_t *eocd;
    uint32_t cd_off;
    uint16_t entries, e;
    int nroms = 0, r;
    const leland_rom *roms;
    uint8_t *got = NULL;
    if (!zip || zip_size < 22 || zip_size > 256u * 1024 * 1024) {
        set_err(err, errlen, "zip size is not usable");
        return -1;
    }
    eocd = find_eocd(zip, (size_t)sz);
    if (!eocd) {
        set_err(err, errlen, "zip directory is missing");
        return -1;
    }
    entries = ru16(eocd + 10);
    cd_off = ru32(eocd + 16);
    roms = leland_roms(leland_machine_id(board), &nroms);
    leland_log_clear(board);
    leland_log(board, "zip load\n");
    got = (uint8_t *)calloc((size_t)nroms, 1);
    if (!got) {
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
        if (strcmp(base, "eeprom-offroad.bin") == 0 && uncomp == 0x80 &&
            (uint64_t)local + 30 <= (uint64_t)sz) {
            const uint8_t *lh = zip + local;
            if (ru32(lh) == 0x04034b50u) {
                uint16_t ln = ru16(lh + 26), en = ru16(lh + 28);
                const uint8_t *payload = lh + 30 + ln + en;
                uint8_t raw[0x80];
                int ok = 0;
                if (method == 0 && comp == uncomp) {
                    memcpy(raw, payload, 0x80);
                    ok = 1;
                } else if (method == 8 && inflate_raw(payload, comp, raw, 0x80) == 0) {
                    ok = 1;
                }
                if (ok) {
                    leland_load_eeprom(board, raw, 0x80);
                    leland_log(board, "EEPROM eeprom-offroad.bin loaded\n");
                }
            }
            continue;
        }
        for (i = 0; i < nroms; i++) {
            const uint8_t *lh;
            uint16_t ln, en;
            const uint8_t *payload;
            uint8_t *raw;
            if (got[i] || !name_ok(&roms[i], base)) continue;
            if (uncomp != roms[i].size) {
                set_err(err, errlen, "%s is %u bytes, expected %u", base, uncomp, roms[i].size);
                free(got);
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
                    return -1;
                }
            } else {
                set_err(err, errlen, "unsupported zip method for %s", base);
                free(raw);
                free(got);
                return -1;
            }
            if (leland_load_bytes(board, roms[i].region, roms[i].offset, raw, uncomp, roms[i].odd) != 0) {
                set_err(err, errlen, "could not place %s", base);
                free(raw);
                free(got);
                return -1;
            }
            {
                uint32_t sum = (uint32_t)crc32(0, raw, (uInt)uncomp);
                uint32_t want = leland_rom_crc(base);
                char line[320];
                if (want && sum != want)
                    snprintf(line, sizeof line, "ROM %s %u bytes CRC %08x expected %08x MISMATCH\n",
                             base, uncomp, sum, want);
                else if (want)
                    snprintf(line, sizeof line, "ROM %s %u bytes CRC %08x ok\n", base, uncomp, sum);
                else
                    snprintf(line, sizeof line, "ROM %s %u bytes CRC %08x unchecked\n", base, uncomp, sum);
                leland_log(board, line);
            }
            free(raw);
            got[i] = 1;
        }
    }
    for (r = 0; r < nroms; r++) {
        if (!got[r]) {
            set_err(err, errlen, "zip is missing %s", roms[r].name);
            {
                char line[120];
                snprintf(line, sizeof line, "MISSING %s\n", roms[r].name);
                leland_log(board, line);
            }
            free(got);
            return -1;
        }
    }
    free(got);
    leland_finish_load(board);
    set_err(err, errlen, "");
    return 0;
}

int leland_load_zip(leland_t *board, const char *path, char *err, size_t errlen) {
    FILE *f = fopen(path, "rb");
    uint8_t *zip = NULL;
    long sz;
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
    {
        int rc = leland_load_zip_mem(board, zip, (size_t)sz, err, errlen);
        free(zip);
        return rc;
    }
}
