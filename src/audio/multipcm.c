/* Yamaha YMW-258-F 'GEW8' / Sega 315-5560 MultiPCM (28 voices).
 * Pure C99 port of MAME 0.276 BSD-3-Clause multipcm.cpp + gew.cpp
 * Copyright-holders: Miguel Angel Horna
 */

#include "arcadeport/audio/multipcm.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum {
    MPCM_VOICES    = 28,
    MPCM_TL_SHIFT  = 12,
    MPCM_EG_SHIFT  = 16,
    MPCM_LFO_SHIFT = 8
};

enum {
    EG_ATTACK  = 0,
    EG_DECAY1  = 1,
    EG_DECAY2  = 2,
    EG_RELEASE = 3
};

typedef struct mpcm_sample {
    uint32_t start;
    uint32_t loop;
    uint32_t end;
    uint8_t  attack_reg;
    uint8_t  decay1_reg;
    uint8_t  decay2_reg;
    uint8_t  decay_level;
    uint8_t  release_reg;
    uint8_t  key_rate_scale;
    uint8_t  lfo_vibrato_reg;
    uint8_t  lfo_amplitude_reg;
    uint8_t  format;
} mpcm_sample;

typedef struct mpcm_eg {
    int32_t volume;
    uint8_t state;
    int32_t attack_rate;
    int32_t decay1_rate;
    int32_t decay2_rate;
    int32_t release_rate;
    int32_t decay_level;
} mpcm_eg;

typedef struct mpcm_lfo {
    uint16_t       phase;
    uint32_t       phase_step;
    const int32_t *table;
    const int32_t *scale;
} mpcm_lfo;

typedef struct mpcm_slot {
    uint8_t     regs[8];
    int         playing;
    mpcm_sample sample;
    uint32_t    offset;
    uint8_t     octave;
    uint16_t    pitch;
    uint32_t    step;
    uint32_t    pan;
    uint32_t    total_level;
    uint32_t    dest_total_level;
    int32_t     total_level_step;
    int32_t     prev_sample;
    mpcm_eg     eg;
    uint8_t     lfo_frequency;
    mpcm_lfo    pitch_lfo;
    uint8_t     vibrato;
    mpcm_lfo    amp_lfo;
    uint8_t     tremolo;
} mpcm_slot;

struct multipcm {
    const uint8_t *rom;
    size_t         rom_bytes;
    uint8_t        bank;
    float          rate;

    int32_t        cur_slot;
    uint32_t       address;
    mpcm_slot      slots[MPCM_VOICES];

    uint32_t       attack_step[64];
    uint32_t       decay_release_step[64];
    uint32_t       freq_step_table[0x400];
    int32_t        left_pan_table[0x800];
    int32_t        right_pan_table[0x800];
    int32_t        linear_to_exp[0x400];
    int32_t        tl_steps[2];

    int32_t        pitch_table[256];
    int32_t        pitch_scale_tables[8][256];
    int32_t        amp_table[256];
    int32_t        amp_scale_tables[8][256];
};

static const int32_t VALUE_TO_CHANNEL[32] = {
     0,  1,  2,  3,  4,  5,  6, -1,
     7,  8,  9, 10, 11, 12, 13, -1,
    14, 15, 16, 17, 18, 19, 20, -1,
    21, 22, 23, 24, 25, 26, 27, -1
};

static const double BASE_TIMES[64] = {
    0,       0,       0,       0,
    6222.95, 4978.37, 4148.66, 3556.01,
    3111.47, 2489.21, 2074.33, 1778.00,
    1555.74, 1244.63, 1037.19, 889.02,
    777.87,  622.31,  518.59,  444.54,
    388.93,  311.16,  259.32,  222.27,
    194.47,  155.60,  129.66,  111.16,
    97.23,   77.82,   64.85,   55.60,
    48.62,   38.91,   32.43,   27.80,
    24.31,   19.46,   16.24,   13.92,
    12.15,   9.75,    8.12,    6.98,
    6.08,    4.90,    4.08,    3.49,
    3.04,    2.49,    2.13,    1.90,
    1.72,    1.41,    1.18,    1.04,
    0.91,    0.73,    0.59,    0.50,
    0.45,    0.45,    0.45,    0.45
};

static const float LFO_FREQ[8] = {
    0.168f, 2.019f, 3.196f, 4.206f, 5.215f, 5.888f, 6.224f, 7.066f
};
static const float PHASE_SCALE_LIMIT[8] = {
    0.0f, 3.378f, 5.065f, 6.750f, 10.114f, 20.170f, 40.180f, 79.307f
};
static const float AMP_SCALE_LIMIT[8] = {
    0.0f, 0.4f, 0.8f, 1.5f, 3.0f, 6.0f, 12.0f, 24.0f
};

static inline uint32_t value_to_fixed(uint32_t bits, float value) {
    return (uint32_t)((float)(1u << bits) * value);
}

static inline uint8_t mpcm_read_byte(const multipcm_t *m, uint32_t addr) {
    addr &= 0x3fffffu;
    if (addr >= 0x100000u && addr < 0x200000u)
        addr = ((uint32_t)(m->bank & 3u) << 20) | (addr & 0x0fffffu);
    if (!m->rom || m->rom_bytes == 0) return 0;
    return m->rom[addr % m->rom_bytes];
}

static uint32_t mpcm_get_rate(const uint32_t *steps, int32_t rate, uint32_t val) {
    if (val == 0) return steps[0];
    if (val == 0xf) return steps[0x3f];
    int r = 4 * (int)val + rate;
    if (r < 0) r = 0;
    if (r > 0x3f) r = 0x3f;
    return steps[r];
}

static void mpcm_eg_calc(const multipcm_t *m, mpcm_slot *slot) {
    int32_t octave = slot->octave;
    if (octave & 8) octave -= 16;
    int32_t rate = (slot->sample.key_rate_scale != 0xf)
        ? ((octave + (int32_t)slot->sample.key_rate_scale) * 2 + ((slot->pitch >> 9) & 1))
        : 0;
    slot->eg.attack_rate  = (int32_t)mpcm_get_rate(m->attack_step, rate, slot->sample.attack_reg);
    slot->eg.decay1_rate  = (int32_t)mpcm_get_rate(m->decay_release_step, rate, slot->sample.decay1_reg);
    slot->eg.decay2_rate  = (int32_t)mpcm_get_rate(m->decay_release_step, rate, slot->sample.decay2_reg);
    slot->eg.release_rate = (int32_t)mpcm_get_rate(m->decay_release_step, rate, slot->sample.release_reg);
    slot->eg.decay_level  = 0xf - (int32_t)slot->sample.decay_level;
}

static int32_t mpcm_eg_update(const multipcm_t *m, mpcm_slot *slot) {
    switch (slot->eg.state) {
    case EG_ATTACK:
        slot->eg.volume += slot->eg.attack_rate;
        if (slot->eg.volume >= (0x3ff << MPCM_EG_SHIFT)) {
            slot->eg.state = EG_DECAY1;
            if (slot->eg.decay1_rate >= (0x400 << MPCM_EG_SHIFT))
                slot->eg.state = EG_DECAY2;
            slot->eg.volume = 0x3ff << MPCM_EG_SHIFT;
        }
        break;
    case EG_DECAY1:
        slot->eg.volume -= slot->eg.decay1_rate;
        if (slot->eg.volume <= 0) slot->eg.volume = 0;
        if ((slot->eg.volume >> (MPCM_EG_SHIFT + 6)) <= slot->eg.decay_level)
            slot->eg.state = EG_DECAY2;
        break;
    case EG_DECAY2:
        slot->eg.volume -= slot->eg.decay2_rate;
        if (slot->eg.volume <= 0) slot->eg.volume = 0;
        break;
    case EG_RELEASE:
        slot->eg.volume -= slot->eg.release_rate;
        if (slot->eg.volume <= 0) {
            slot->eg.volume = 0;
            slot->playing = 0;
        }
        break;
    default:
        return 1 << MPCM_TL_SHIFT;
    }
    return m->linear_to_exp[(slot->eg.volume >> MPCM_EG_SHIFT) & 0x3ff];
}

static void mpcm_lfo_compute_step(const multipcm_t *m, mpcm_lfo *lfo, uint32_t freq, uint32_t scale, int is_amp) {
    float step = LFO_FREQ[freq & 7u] * 256.0f / m->rate;
    lfo->phase_step = (uint32_t)((float)(1u << MPCM_LFO_SHIFT) * step);
    if (is_amp) {
        lfo->table = m->amp_table;
        lfo->scale = m->amp_scale_tables[scale & 7u];
    } else {
        lfo->table = m->pitch_table;
        lfo->scale = m->pitch_scale_tables[scale & 7u];
    }
}

static inline int32_t mpcm_lfo_step(mpcm_lfo *lfo) {
    lfo->phase = (uint16_t)(lfo->phase + lfo->phase_step);
    if (!lfo->table || !lfo->scale) return 1 << MPCM_TL_SHIFT;
    int32_t p = lfo->table[(lfo->phase >> MPCM_LFO_SHIFT) & 0xffu];
    return lfo->scale[p & 0xff] << (MPCM_TL_SHIFT - MPCM_LFO_SHIFT);
}

static void mpcm_update_step(const multipcm_t *m, mpcm_slot *slot) {
    uint8_t oct = (uint8_t)((slot->octave - 1) & 0xfu);
    uint32_t pitch = m->freq_step_table[slot->pitch & 0x3ffu];
    if (oct & 8u) pitch >>= (16 - oct);
    else          pitch <<= oct;
    slot->step = (uint32_t)((float)pitch / m->rate);
}

static void mpcm_retrigger(const multipcm_t *m, mpcm_slot *slot) {
    slot->offset = 0;
    slot->prev_sample = 0;
    slot->total_level = slot->dest_total_level << MPCM_TL_SHIFT;
    mpcm_eg_calc(m, slot);
    slot->eg.state = EG_ATTACK;
    slot->eg.volume = 0;
}

static void mpcm_init_sample(const multipcm_t *m, mpcm_sample *s, uint32_t index) {
    uint32_t a = index * 12u;
    s->start = ((uint32_t)mpcm_read_byte(m, a) << 16)
             | ((uint32_t)mpcm_read_byte(m, a + 1) << 8)
             |  (uint32_t)mpcm_read_byte(m, a + 2);
    s->format = (uint8_t)((s->start >> 20) & 0xfeu);
    s->start &= 0x3fffffu;
    s->loop = ((uint32_t)mpcm_read_byte(m, a + 3) << 8) | mpcm_read_byte(m, a + 4);
    s->end  = 0x10000u - (((uint32_t)mpcm_read_byte(m, a + 5) << 8) | mpcm_read_byte(m, a + 6));
    s->lfo_vibrato_reg   = mpcm_read_byte(m, a + 7);
    s->attack_reg        = (mpcm_read_byte(m, a + 8) >> 4) & 0xfu;
    s->decay1_reg        = mpcm_read_byte(m, a + 8) & 0xfu;
    s->decay_level       = (mpcm_read_byte(m, a + 9) >> 4) & 0xfu;
    s->decay2_reg        = mpcm_read_byte(m, a + 9) & 0xfu;
    s->key_rate_scale    = (mpcm_read_byte(m, a + 10) >> 4) & 0xfu;
    s->release_reg       = mpcm_read_byte(m, a + 10) & 0xfu;
    s->lfo_amplitude_reg = mpcm_read_byte(m, a + 11) & 0xfu;
}

static void mpcm_write_slot(multipcm_t *m, mpcm_slot *slot, int32_t reg, uint8_t data) {
    slot->regs[reg] = data;
    switch (reg) {
    case 0:
        slot->pan = (data >> 4) & 0xfu;
        break;
    case 1:
        mpcm_init_sample(m, &slot->sample, (uint32_t)slot->regs[1] | (((uint32_t)slot->regs[2] & 1u) << 8));
        mpcm_write_slot(m, slot, 6, slot->sample.lfo_vibrato_reg);
        mpcm_write_slot(m, slot, 7, slot->sample.lfo_amplitude_reg);
        if (slot->playing) mpcm_retrigger(m, slot);
        break;
    case 2:
    case 3:
        slot->octave = slot->regs[3] >> 4;
        slot->pitch  = (uint16_t)(((slot->regs[3] & 0xfu) << 6) | (slot->regs[2] >> 2));
        mpcm_update_step(m, slot);
        break;
    case 4:
        if (data & 0x80u) {
            slot->playing = 1;
            mpcm_retrigger(m, slot);
        } else if (slot->playing) {
            if (slot->sample.release_reg != 0xfu) slot->eg.state = EG_RELEASE;
            else slot->playing = 0;
        }
        break;
    case 5:
        slot->dest_total_level = (data >> 1) & 0x7fu;
        if (!(data & 1u)) {
            if ((slot->total_level >> MPCM_TL_SHIFT) > slot->dest_total_level)
                slot->total_level_step = m->tl_steps[0];
            else
                slot->total_level_step = m->tl_steps[1];
        } else {
            slot->total_level = slot->dest_total_level << MPCM_TL_SHIFT;
        }
        break;
    case 6:
    case 7:
        slot->lfo_frequency = (slot->regs[6] >> 3) & 7u;
        slot->vibrato = slot->regs[6] & 7u;
        slot->tremolo = slot->regs[7] & 7u;
        if (data) {
            mpcm_lfo_compute_step(m, &slot->pitch_lfo, slot->lfo_frequency, slot->vibrato, 0);
            mpcm_lfo_compute_step(m, &slot->amp_lfo,   slot->lfo_frequency, slot->tremolo, 1);
        }
        break;
    }
}

multipcm_t *multipcm_create(const uint8_t *rom, size_t rom_bytes, uint32_t clock_hz) {
    multipcm_t *m = (multipcm_t *)calloc(1, sizeof(*m));
    if (!m) return NULL;
    m->rom = rom;
    m->rom_bytes = rom_bytes;
    m->rate = (float)clock_hz / 224.0f;

    /* Volume + pan table */
    for (int level = 0; level < 0x80; level++) {
        float vol_db = (float)level * (-24.0f) / 64.0f;
        float tl = powf(10.0f, vol_db / 20.0f) / 4.0f;
        for (int pan = 0; pan < 0x10; pan++) {
            float pl, pr;
            if (pan == 0x8) { pl = 0.0f; pr = 0.0f; }
            else if (pan == 0x0) { pl = 1.0f; pr = 1.0f; }
            else if (pan & 0x8) {
                pl = 1.0f;
                int inv = 0x10 - pan;
                pr = ((inv & 7) == 7) ? 0.0f : powf(10.0f, ((float)inv * -12.0f / 4.0f) / 20.0f);
            } else {
                pr = 1.0f;
                pl = ((pan & 7) == 7) ? 0.0f : powf(10.0f, ((float)pan * -12.0f / 4.0f) / 20.0f);
            }
            m->left_pan_table[(pan << 7) | level]  = (int32_t)value_to_fixed(MPCM_TL_SHIFT, pl * tl);
            m->right_pan_table[(pan << 7) | level] = (int32_t)value_to_fixed(MPCM_TL_SHIFT, pr * tl);
        }
    }

    for (int i = 0; i < 0x400; i++) {
        float fcent = m->rate * (1024.0f + (float)i) / 1024.0f;
        m->freq_step_table[i] = value_to_fixed(MPCM_TL_SHIFT, fcent);
    }

    for (int i = 4; i < 0x40; i++) {
        m->attack_step[i]        = (uint32_t)((float)(0x400 << MPCM_EG_SHIFT) / (float)(BASE_TIMES[i] * 44100.0 / 1000.0));
        m->decay_release_step[i] = (uint32_t)((float)(0x400 << MPCM_EG_SHIFT) / (float)(BASE_TIMES[i] * 14.32833 * 44100.0 / 1000.0));
    }
    m->attack_step[0x3f] = 0x400u << MPCM_EG_SHIFT;

    m->tl_steps[0] = (int32_t)(-(float)(0x80 << MPCM_TL_SHIFT) / (78.2f * 44100.0f / 1000.0f));
    m->tl_steps[1] = (int32_t)( (float)(0x80 << MPCM_TL_SHIFT) / (78.2f * 2.0f * 44100.0f / 1000.0f));

    for (int i = 0; i < 0x400; i++) {
        float db = -(96.0f - (96.0f * (float)i / (float)0x400));
        m->linear_to_exp[i] = (int32_t)value_to_fixed(MPCM_TL_SHIFT, powf(10.0f, db / 20.0f));
    }

    for (int i = 0; i < 256; i++) {
        if (i < 64)       m->pitch_table[i] = i * 2 + 128;
        else if (i < 128) m->pitch_table[i] = 383 - i * 2;
        else if (i < 192) m->pitch_table[i] = 384 - i * 2;
        else              m->pitch_table[i] = i * 2 - 383;
        m->amp_table[i] = (i < 128) ? (255 - i * 2) : (i * 2 - 256);
    }
    for (int t = 0; t < 8; t++) {
        float plim = PHASE_SCALE_LIMIT[t];
        for (int i = -128; i < 128; i++)
            m->pitch_scale_tables[t][i + 128] = (int32_t)value_to_fixed(MPCM_LFO_SHIFT, powf(2.0f, (plim * (float)i / 128.0f) / 1200.0f));
        float alim = -AMP_SCALE_LIMIT[t];
        for (int i = 0; i < 256; i++)
            m->amp_scale_tables[t][i] = (int32_t)value_to_fixed(MPCM_LFO_SHIFT, powf(10.0f, (alim * (float)i / 256.0f) / 20.0f));
    }

    multipcm_reset(m);
    return m;
}

void multipcm_destroy(multipcm_t *m) { free(m); }

void multipcm_reset(multipcm_t *m) {
    if (!m) return;
    m->bank = 0;
    m->cur_slot = 0;
    m->address = 0;
    memset(m->slots, 0, sizeof(m->slots));
}

void multipcm_set_bank(multipcm_t *m, uint8_t bank) {
    if (m) m->bank = bank & 3u;
}

uint8_t multipcm_read(const multipcm_t *m) { (void)m; return 0; }

void multipcm_write(multipcm_t *m, uint32_t offset, uint8_t data) {
    if (!m) return;
    switch (offset & 3u) {
    case 0:
        if (m->cur_slot >= 0 && m->cur_slot < MPCM_VOICES)
            mpcm_write_slot(m, &m->slots[m->cur_slot], (int32_t)m->address, data);
        break;
    case 1:
        m->cur_slot = VALUE_TO_CHANNEL[data & 0x1fu];
        break;
    case 2:
        m->address = (data > 7u) ? 7u : data;
        break;
    }
}

void multipcm_mix_s32(multipcm_t *m, int32_t *lr_accum, int n_frames) {
    if (!m || !lr_accum || n_frames <= 0) return;
    for (int i = 0; i < n_frames; i++) {
        int32_t smpl = 0, smpr = 0;
        for (int sl = 0; sl < MPCM_VOICES; sl++) {
            mpcm_slot *slot = &m->slots[sl];
            if (!slot->playing) continue;
            uint32_t vol = ((slot->total_level >> MPCM_TL_SHIFT) & 0x7fu) | ((slot->pan & 0xfu) << 7);
            uint32_t spos = slot->offset >> MPCM_TL_SHIFT;
            uint32_t step = slot->step;
            int32_t fpart = (int32_t)(slot->offset & ((1u << MPCM_TL_SHIFT) - 1u));
            int32_t csample;

            if (slot->sample.format & 4u) {
                uint32_t adr = slot->sample.start + (spos >> 1) * 3u;
                if (!(spos & 1u)) {
                    int16_t w0 = (int16_t)(((uint16_t)mpcm_read_byte(m, adr) << 8)
                                         | ((uint16_t)(mpcm_read_byte(m, adr + 1) & 0x0fu) << 4));
                    csample = w0;
                } else {
                    int16_t w0 = (int16_t)(((uint16_t)mpcm_read_byte(m, adr + 2) << 8)
                                         |  (uint16_t)(mpcm_read_byte(m, adr + 1) & 0xf0u));
                    csample = w0;
                }
            } else {
                csample = (int16_t)((uint16_t)mpcm_read_byte(m, slot->sample.start + spos) << 8);
            }

            int32_t sample = (csample * fpart + slot->prev_sample * ((1 << MPCM_TL_SHIFT) - fpart)) >> MPCM_TL_SHIFT;

            if (slot->vibrato) {
                step = (uint32_t)(((uint64_t)step * (uint64_t)mpcm_lfo_step(&slot->pitch_lfo)) >> MPCM_TL_SHIFT);
            }

            slot->offset += step;
            if (spos ^ (slot->offset >> MPCM_TL_SHIFT))
                slot->prev_sample = csample;

            if (slot->offset >= (slot->sample.end << MPCM_TL_SHIFT)) {
                uint32_t loop_len = (slot->sample.end > slot->sample.loop)
                    ? (slot->sample.end - slot->sample.loop) : 1u;
                slot->offset -= loop_len << MPCM_TL_SHIFT;
            }

            if ((slot->total_level >> MPCM_TL_SHIFT) != slot->dest_total_level)
                slot->total_level = (uint32_t)((int32_t)slot->total_level + slot->total_level_step);

            if (slot->tremolo) {
                sample = (int32_t)(((int64_t)sample * (int64_t)mpcm_lfo_step(&slot->amp_lfo)) >> MPCM_TL_SHIFT);
            }

            sample = (sample * mpcm_eg_update(m, slot)) >> 10;
            smpl += (m->left_pan_table[vol]  * sample) >> MPCM_TL_SHIFT;
            smpr += (m->right_pan_table[vol] * sample) >> MPCM_TL_SHIFT;
        }
        lr_accum[i * 2 + 0] += smpl;
        lr_accum[i * 2 + 1] += smpr;
    }
}
