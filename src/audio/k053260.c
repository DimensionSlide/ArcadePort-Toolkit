/*
 * Konami 053260 KDSC — 4-voice PCM/KADPCM sound chip + host comm ports.
 * Derived from MAME 0.276 devices/sound/k053260.{h,cpp}
 * (BSD-3-Clause, copyright Ernesto Corvi, Alex W. Jackson).
 */
#include "arcadeport/k053260.h"
#include <string.h>

#define CLOCKS_PER_SAMPLE 64

static const int pan_mul[8][2] = {
    {     0,     0 },
    { 65536,     0 },
    { 59870, 26656 },
    { 53684, 37950 },
    { 46341, 46341 },
    { 37950, 53684 },
    { 26656, 59870 },
    {     0, 65536 }
};

static const int8_t kadpcm_table[16] = {
    0, 1, 2, 4, 8, 16, 32, 64, -128, -64, -32, -16, -8, -4, -2, -1
};

static inline uint8_t k_rom_byte(const k053260_t *k, uint32_t addr) {
    if (!k->rom || k->rom_size == 0) return 0;
    addr &= 0x1fffffu;
    return (addr < k->rom_size) ? k->rom[addr] : 0;
}

static void voice_update_pan(k053260_voice_t *v) {
    v->pan_volume[0] = (int)v->volume * pan_mul[v->pan & 7][0];
    v->pan_volume[1] = (int)v->volume * pan_mul[v->pan & 7][1];
}

static void voice_reset(k053260_voice_t *v) {
    memset(v, 0, sizeof(*v));
    voice_update_pan(v);
}

static void voice_key_on(k053260_voice_t *v) {
    v->position = v->kadpcm ? 1u : 0u;
    v->counter = 0x1000 - CLOCKS_PER_SAMPLE;
    v->output = 0;
    v->playing = 1;
}

static void voice_key_off(k053260_voice_t *v) {
    v->position = 0;
    v->output = 0;
    v->playing = 0;
}

void k053260_init(k053260_t *k, const uint8_t *rom, uint32_t rom_size) {
    memset(k, 0, sizeof(*k));
    k->rom = rom;
    k->rom_size = rom_size;
    k053260_reset(k);
}

void k053260_reset(k053260_t *k) {
    memset(k->portdata, 0, sizeof(k->portdata));
    k->keyon = 0;
    k->mode = 0;
    for (int i = 0; i < 4; i++) voice_reset(&k->voice[i]);
}

uint8_t k053260_main_read(const k053260_t *k, uint8_t offset) {
    return k->portdata[2 + (offset & 1)];
}

void k053260_main_write(k053260_t *k, uint8_t offset, uint8_t data) {
    k->portdata[offset & 1] = data;
}

uint8_t k053260_read(k053260_t *k, uint8_t offset) {
    offset &= 0x3fu;
    switch (offset) {
        case 0x00:
        case 0x01:
            return k->portdata[offset];
        case 0x29: {
            uint8_t ret = 0;
            for (int i = 0; i < 4; i++)
                if (k->voice[i].playing) ret |= (uint8_t)(1u << i);
            return ret;
        }
        case 0x2e:
            if (k->mode & 1u) {
                uint32_t offs = k->voice[0].start + k->voice[0].position;
                k->voice[0].position = (k->voice[0].position + 1u) & 0xffffu;
                return k_rom_byte(k, offs);
            }
            return 0;
        default:
            return 0;
    }
}

void k053260_write(k053260_t *k, uint8_t offset, uint8_t data) {
    offset &= 0x3fu;
    if (offset >= 0x08u && offset <= 0x27u) {
        k053260_voice_t *v = &k->voice[(offset - 8u) >> 3];
        switch (offset & 7u) {
            case 0: v->pitch  = (uint16_t)((v->pitch  & 0x0f00u) | data); break;
            case 1: v->pitch  = (uint16_t)((v->pitch  & 0x00ffu) | (((uint16_t)data << 8) & 0x0f00u)); break;
            case 2: v->length = (uint16_t)((v->length & 0xff00u) | data); break;
            case 3: v->length = (uint16_t)((v->length & 0x00ffu) | ((uint16_t)data << 8)); break;
            case 4: v->start  = (v->start & 0x1fff00u) | data; break;
            case 5: v->start  = (v->start & 0x1f00ffu) | ((uint32_t)data << 8); break;
            case 6: v->start  = (v->start & 0x00ffffu) | (((uint32_t)data << 16) & 0x1f0000u); break;
            case 7: v->volume = data & 0x7fu; voice_update_pan(v); break;
        }
        return;
    }
    switch (offset) {
        case 0x02:
        case 0x03:
            k->portdata[offset] = data;
            break;
        case 0x28: {
            uint8_t rising = (uint8_t)(data & (uint8_t)~k->keyon);
            for (int i = 0; i < 4; i++) {
                k->voice[i].reverse = (data >> (i + 4)) & 1u;
                if (rising & (1u << i)) voice_key_on(&k->voice[i]);
                else if (!(data & (1u << i))) voice_key_off(&k->voice[i]);
            }
            k->keyon = data;
            break;
        }
        case 0x2a:
            for (int i = 0; i < 4; i++) {
                k->voice[i].loop   = (data >> i) & 1u;
                k->voice[i].kadpcm = (data >> (i + 4)) & 1u;
            }
            break;
        case 0x2c:
            k->voice[0].pan = data & 7u;        voice_update_pan(&k->voice[0]);
            k->voice[1].pan = (data >> 3) & 7u; voice_update_pan(&k->voice[1]);
            break;
        case 0x2d:
            k->voice[2].pan = data & 7u;        voice_update_pan(&k->voice[2]);
            k->voice[3].pan = (data >> 3) & 7u; voice_update_pan(&k->voice[3]);
            break;
        case 0x2f:
            k->mode = data;
            break;
        default:
            break;
    }
}

void k053260_step(k053260_t *k, int *left, int *right) {
    if (!(k->mode & 2u)) {
        *left = 0;
        *right = 0;
        return;
    }
    int32_t outL = 0, outR = 0;
    for (int i = 0; i < 4; i++) {
        k053260_voice_t *v = &k->voice[i];
        if (!v->playing) continue;
        v->counter += CLOCKS_PER_SAMPLE;
        while (v->counter >= 0x1000) {
            v->counter = v->counter - 0x1000 + v->pitch;
            uint32_t bytepos = (++v->position) >> (v->kadpcm ? 1 : 0);
            if (bytepos > v->length) {
                if (v->loop) {
                    v->position = 0;
                    v->output = 0;
                    bytepos = 0;
                } else {
                    v->playing = 0;
                    break;
                }
            }
            uint32_t addr = v->reverse ? (v->start - bytepos) : (v->start + bytepos);
            uint8_t romdata = k_rom_byte(k, addr);
            if (v->kadpcm) {
                if (v->position & 1u) romdata >>= 4;
                v->output = (int8_t)(v->output + kadpcm_table[romdata & 0x0fu]);
            } else {
                v->output = (int8_t)romdata;
            }
        }
        if (v->playing) {
            outL += ((int32_t)v->output * v->pan_volume[0]) >> 15;
            outR += ((int32_t)v->output * v->pan_volume[1]) >> 15;
        }
    }
    if (outL > 32767) outL = 32767; else if (outL < -32768) outL = -32768;
    if (outR > 32767) outR = 32767; else if (outR < -32768) outR = -32768;
    *left = (int)outL;
    *right = (int)outR;
}
