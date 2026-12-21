#include "arcadeport/boards/qsound_hle.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum {
    DATA_PAN_TAB = 0x110,
    DATA_ADPCM_TAB = 0x9dc,
    DATA_FILTER_TAB = 0xd53,
    STATE_BOOT = 0x000,
    STATE_INIT1 = 0x288,
    STATE_INIT2 = 0x61a,
    STATE_REFRESH1 = 0x039,
    STATE_REFRESH2 = 0x04f,
    STATE_NORMAL1 = 0x314,
    STATE_NORMAL2 = 0x6b2
};
#define PAN_TABLE_DRY 0
#define PAN_TABLE_WET 98
#define PAN_TABLE_CH_OFFSET 196
#define FILTER_ENTRY_SIZE 95
#define DELAY_BASE_OFFSET 0x554
#define DELAY_BASE_OFFSET2 0x53c

typedef struct { uint16_t bank; int16_t addr; uint16_t phase, rate; int16_t loop_len, end_addr, volume, echo; } qs_voice;
typedef struct { uint16_t start_addr, end_addr, bank; int16_t volume; uint16_t flag; int16_t cur_vol, step_size; uint16_t cur_addr; } qs_adpcm;
typedef struct { int tap_count, delay_pos; uint16_t table_pos; int16_t taps[95], delay_line[95]; } qs_fir;
typedef struct { int16_t delay, volume, write_pos, read_pos, delay_line[51]; } qs_delay;
typedef struct { uint16_t end_pos; int16_t feedback, length, last_sample, delay_line[1024], delay_pos; } qs_echo;

struct qsound_hle {
    const uint8_t *samples;
    uint32_t samples_size;
    uint16_t dsp[0x1000];
    int have_dsp;
    uint16_t data_latch;
    int16_t out[2];
    qs_voice voice[16];
    qs_adpcm adpcm[3];
    uint16_t voice_pan[19];
    int16_t voice_output[19];
    qs_echo echo;
    qs_fir filter[2], alt_filter[2];
    qs_delay wet[2], dry[2];
    uint16_t state, next_state, delay_update;
    int state_counter, ready_flag;
    void *regmap[256];
};

static int32_t clamp32(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* Built-in approximation of the DSP tables (no BIOS in the repo):
   - pan tables: constant-power curve over the 0x10..0x30 pan positions,
     the same law MAME used before the DSP tables were known;
   - output filters: pass-through (the last tap carries the signal);
   - ADPCM step factors: the common 4-bit ADPCM factors. */
static void approx_tables(uint16_t *dsp) {
    static const int adpcm_factor[16] = { 57, 57, 57, 57, 77, 102, 128, 153, 57, 57, 57, 57, 77, 102, 128, 153 };
    int i, side;
    memset(dsp, 0, sizeof(uint16_t) * 0x1000);
    for (side = 0; side < 2; side++) {
        for (i = 0; i < 0x62; i++) {
            int pan = i - 0x10;
            double g;
            if (pan < 0) pan = 0;
            if (pan > 0x20) pan = 0x20;
            /* side 0 = left: loud at small pan; side 1 = right */
            g = side == 0 ? sqrt((double)(0x20 - pan) / 32.0) : sqrt((double)pan / 32.0);
            dsp[(DATA_PAN_TAB + side * PAN_TABLE_CH_OFFSET + i) & 0xfff] = (uint16_t)(int16_t)-(int)(g * 0x4000);
            dsp[(DATA_PAN_TAB + side * PAN_TABLE_CH_OFFSET + PAN_TABLE_WET + i) & 0xfff] = 0;
        }
    }
    for (i = 0; i < 16; i++)
        dsp[DATA_ADPCM_TAB + 8 - 8 + i] = (uint16_t)adpcm_factor[i];
    /* filters: taps all zero except the last one, which passes the input
       (apply() computes out = -(tap * in) << 2, so -0x4000 gives in << 16) */
    for (i = 0; i < 5 * FILTER_ENTRY_SIZE + 16; i++)
        dsp[(DATA_FILTER_TAB + i) & 0xfff] = 0;
    dsp[(DATA_FILTER_TAB + FILTER_ENTRY_SIZE * 1 + 94) & 0xfff] = (uint16_t)(int16_t)-0x4000;
    dsp[(DATA_FILTER_TAB + FILTER_ENTRY_SIZE * 2 + 94) & 0xfff] = (uint16_t)(int16_t)-0x4000;
    dsp[0xf73 + 44] = (uint16_t)(int16_t)-0x4000;
    dsp[0xfa4 + 44] = (uint16_t)(int16_t)-0x4000;
    dsp[0xf73 + 43] = (uint16_t)(int16_t)-0x4000;
    dsp[0xfa4 + 43] = (uint16_t)(int16_t)-0x4000;
}

static uint16_t dsp_rom(const qsound_hle_t *q, uint16_t a) { return q->dsp[a & 0xfff]; }

static int16_t read_sample(const qsound_hle_t *q, uint16_t bank, uint16_t address) {
    uint32_t a;
    bank &= 0x7fff;
    a = ((uint32_t)bank << 16) | address;
    if (!q->samples || a >= q->samples_size) return 0;
    return (int16_t)(q->samples[a] << 8);
}

static void init_register_map(qsound_hle_t *q) {
    int i;
    memset(q->regmap, 0, sizeof q->regmap);
    for (i = 0; i < 16; i++) {
        q->regmap[(i << 3) + 0] = &q->voice[(i + 1) % 16].bank;
        q->regmap[(i << 3) + 1] = &q->voice[i].addr;
        q->regmap[(i << 3) + 2] = &q->voice[i].rate;
        q->regmap[(i << 3) + 3] = &q->voice[i].phase;
        q->regmap[(i << 3) + 4] = &q->voice[i].loop_len;
        q->regmap[(i << 3) + 5] = &q->voice[i].end_addr;
        q->regmap[(i << 3) + 6] = &q->voice[i].volume;
        q->regmap[i + 0x80] = &q->voice_pan[i];
        q->regmap[i + 0xba] = &q->voice[i].echo;
    }
    for (i = 0; i < 3; i++) {
        q->regmap[(i << 2) + 0xca] = &q->adpcm[i].start_addr;
        q->regmap[(i << 2) + 0xcb] = &q->adpcm[i].end_addr;
        q->regmap[(i << 2) + 0xcc] = &q->adpcm[i].bank;
        q->regmap[(i << 2) + 0xcd] = &q->adpcm[i].volume;
        q->regmap[i + 0xd6] = &q->adpcm[i].flag;
        q->regmap[i + 0x90] = &q->voice_pan[16 + i];
    }
    q->regmap[0x93] = &q->echo.feedback;
    q->regmap[0xd9] = &q->echo.end_pos;
    q->regmap[0xe2] = &q->delay_update;
    q->regmap[0xe3] = &q->next_state;
    for (i = 0; i < 2; i++) {
        q->regmap[(i << 1) + 0xda] = &q->filter[i].table_pos;
        q->regmap[(i << 1) + 0xde] = &q->wet[i].delay;
        q->regmap[(i << 1) + 0xe4] = &q->wet[i].volume;
        q->regmap[(i << 1) + 0xdb] = &q->alt_filter[i].table_pos;
        q->regmap[(i << 1) + 0xdf] = &q->dry[i].delay;
        q->regmap[(i << 1) + 0xe5] = &q->dry[i].volume;
    }
}

qsound_hle_t *qs_create(void) {
    qsound_hle_t *q = (qsound_hle_t *)calloc(1, sizeof *q);
    if (!q) return NULL;
    approx_tables(q->dsp);
    init_register_map(q);
    qs_reset(q);
    return q;
}
void qs_destroy(qsound_hle_t *q) { free(q); }
void qs_reset(qsound_hle_t *q) {
    q->ready_flag = 0;
    q->out[0] = q->out[1] = 0;
    q->state = STATE_BOOT;
    q->state_counter = 0;
    q->next_state = 0;
}
void qs_set_samples(qsound_hle_t *q, const uint8_t *rom, uint32_t size) { q->samples = rom; q->samples_size = size; }
int qs_set_dsp_rom(qsound_hle_t *q, const uint8_t *rom, uint32_t size) {
    int i;
    if (!rom || size < 0x2000) return 0;
    for (i = 0; i < 0x1000; i++) q->dsp[i] = (uint16_t)(rom[i * 2] | (rom[i * 2 + 1] << 8));
    q->have_dsp = 1;
    return 1;
}
int qs_has_dsp_rom(const qsound_hle_t *q) { return q->have_dsp; }

void qs_w(qsound_hle_t *q, int offset, uint8_t data) {
    switch (offset) {
    case 0: q->data_latch = (uint16_t)((q->data_latch & 0x00ff) | (data << 8)); break;
    case 1: q->data_latch = (uint16_t)((q->data_latch & 0xff00) | data); break;
    case 2: {
        uint16_t *dst = (uint16_t *)q->regmap[data];
        if (dst) *dst = q->data_latch;
        q->ready_flag = 0;
        break;
    }
    default: break;
    }
}
uint8_t qs_r(qsound_hle_t *q) { return (uint8_t)q->ready_flag; }

static void state_init(qsound_hle_t *q) {
    int mode = (q->state == STATE_INIT2) ? 1 : 0, i;
    if (q->state_counter >= 2) {
        q->state_counter = 0;
        q->state = q->next_state;
        return;
    } else if (q->state_counter == 1) {
        q->state_counter++;
        return;
    }
    memset(q->voice, 0, sizeof q->voice);
    memset(q->adpcm, 0, sizeof q->adpcm);
    memset(q->filter, 0, sizeof q->filter);
    memset(q->alt_filter, 0, sizeof q->alt_filter);
    memset(q->wet, 0, sizeof q->wet);
    memset(q->dry, 0, sizeof q->dry);
    memset(&q->echo, 0, sizeof q->echo);
    for (i = 0; i < 19; i++) { q->voice_pan[i] = DATA_PAN_TAB + 0x10; q->voice_output[i] = 0; }
    for (i = 0; i < 16; i++) q->voice[i].bank = 0x8000;
    for (i = 0; i < 3; i++) q->adpcm[i].bank = 0x8000;
    if (mode == 0) {
        q->wet[0].delay = 0; q->dry[0].delay = 46;
        q->wet[1].delay = 0; q->dry[1].delay = 48;
        q->filter[0].table_pos = DATA_FILTER_TAB + FILTER_ENTRY_SIZE * 1;
        q->filter[1].table_pos = DATA_FILTER_TAB + FILTER_ENTRY_SIZE * 2;
        q->echo.end_pos = DELAY_BASE_OFFSET + 6;
        q->next_state = STATE_REFRESH1;
    } else {
        q->wet[0].delay = 1; q->dry[0].delay = 0;
        q->wet[1].delay = 0; q->dry[1].delay = 0;
        q->filter[0].table_pos = 0xf73; q->filter[1].table_pos = 0xfa4;
        q->alt_filter[0].table_pos = 0xf73; q->alt_filter[1].table_pos = 0xfa4;
        q->echo.end_pos = DELAY_BASE_OFFSET2 + 6;
        q->next_state = STATE_REFRESH2;
    }
    q->wet[0].volume = 0x3fff; q->dry[0].volume = 0x3fff;
    q->wet[1].volume = 0x3fff; q->dry[1].volume = 0x3fff;
    q->delay_update = 1;
    q->ready_flag = 0;
    q->state_counter = 1;
}

static void refresh_1(qsound_hle_t *q) {
    int ch, i;
    for (ch = 0; ch < 2; ch++) {
        q->filter[ch].delay_pos = 0;
        q->filter[ch].tap_count = 95;
        for (i = 0; i < 95; i++) q->filter[ch].taps[i] = (int16_t)dsp_rom(q, (uint16_t)(q->filter[ch].table_pos + i));
    }
    q->state = q->next_state = STATE_NORMAL1;
}
static void refresh_2(qsound_hle_t *q) {
    int ch, i;
    for (ch = 0; ch < 2; ch++) {
        q->filter[ch].delay_pos = 0;
        q->filter[ch].tap_count = 45;
        for (i = 0; i < 45; i++) q->filter[ch].taps[i] = (int16_t)dsp_rom(q, (uint16_t)(q->filter[ch].table_pos + i));
        q->alt_filter[ch].delay_pos = 0;
        q->alt_filter[ch].tap_count = 44;
        for (i = 0; i < 44; i++) q->alt_filter[ch].taps[i] = (int16_t)dsp_rom(q, (uint16_t)(q->alt_filter[ch].table_pos + i));
    }
    q->state = q->next_state = STATE_NORMAL2;
}

static int16_t voice_update(qsound_hle_t *q, qs_voice *v, int32_t *echo_out) {
    int16_t output = (int16_t)((v->volume * read_sample(q, v->bank, (uint16_t)v->addr)) >> 14);
    int32_t new_phase;
    *echo_out += (output * v->echo) << 2;
    new_phase = v->rate + (((int32_t)v->addr << 12) | (v->phase >> 4));
    if ((new_phase >> 12) >= v->end_addr) new_phase -= ((int32_t)v->loop_len << 12);
    new_phase = clamp32(new_phase, -0x8000000, 0x7ffffff);
    v->addr = (int16_t)(new_phase >> 12);
    v->phase = (uint16_t)((new_phase << 4) & 0xffff);
    return output;
}

static int16_t adpcm_update(qsound_hle_t *q, qs_adpcm *a, int16_t curr, int nibble) {
    int step;
    int32_t delta;
    if (!nibble) {
        if (a->cur_addr == a->end_addr) a->cur_vol = 0;
        if (a->flag) {
            curr = 0;
            a->flag = 0;
            a->step_size = 10;
            a->cur_vol = a->volume;
            a->cur_addr = a->start_addr;
        }
        step = read_sample(q, a->bank, a->cur_addr) >> 8;
    } else {
        step = read_sample(q, a->bank, a->cur_addr++) >> 4;
    }
    step = (int8_t)step >> 4; /* sign-extend the nibble */
    delta = ((1 + abs(step << 1)) * a->step_size) >> 1;
    if (step <= 0) delta = -delta;
    delta += curr;
    delta = clamp32(delta, -32768, 32767);
    a->step_size = (int16_t)(((int16_t)dsp_rom(q, (uint16_t)(DATA_ADPCM_TAB + 8 + step)) * a->step_size) >> 6);
    a->step_size = (int16_t)clamp32(a->step_size, 1, 2000);
    return (int16_t)((delta * a->cur_vol) >> 16);
}

static int16_t echo_apply(qs_echo *e, int32_t input) {
    int32_t old_sample = e->delay_line[e->delay_pos];
    int32_t last = e->last_sample, new_sample;
    e->last_sample = (int16_t)old_sample;
    old_sample = (old_sample + last) >> 1;
    new_sample = input + ((old_sample * e->feedback) << 2);
    e->delay_line[e->delay_pos++] = (int16_t)(new_sample >> 16);
    if (e->delay_pos >= e->length) e->delay_pos = 0;
    return (int16_t)old_sample;
}

static int32_t fir_apply(qs_fir *f, int16_t input) {
    int32_t output = 0, tap = 0;
    if (f->tap_count < 1) return (int32_t)input << 16;
    for (; tap < f->tap_count - 1; tap++) {
        output -= (f->taps[tap] * f->delay_line[f->delay_pos++]) << 2;
        if (f->delay_pos >= f->tap_count - 1) f->delay_pos = 0;
    }
    output -= (f->taps[tap] * input) << 2;
    f->delay_line[f->delay_pos++] = input;
    if (f->delay_pos >= f->tap_count - 1) f->delay_pos = 0;
    return output;
}

static int32_t delay_apply(qs_delay *d, int32_t input) {
    int32_t output;
    d->delay_line[d->write_pos++] = (int16_t)(input >> 16);
    if (d->write_pos >= 51) d->write_pos = 0;
    output = d->delay_line[d->read_pos++] * d->volume;
    if (d->read_pos >= 51) d->read_pos = 0;
    return output;
}
static void delay_update(qs_delay *d) {
    int p = (d->write_pos - d->delay) % 51;
    d->read_pos = (int16_t)(p < 0 ? p + 51 : p);
}

static void normal_update(qsound_hle_t *q) {
    int i, ch;
    int32_t echo_input = 0;
    int16_t echo_output;
    int adpcm_voice;
    q->ready_flag = 0x80;
    if (q->state == STATE_NORMAL2) q->echo.length = (int16_t)(q->echo.end_pos - DELAY_BASE_OFFSET2);
    else q->echo.length = (int16_t)(q->echo.end_pos - DELAY_BASE_OFFSET);
    q->echo.length = (int16_t)clamp32(q->echo.length, 0, 1024);
    for (i = 0; i < 16; i++) q->voice_output[i] = voice_update(q, &q->voice[i], &echo_input);
    adpcm_voice = q->state_counter % 3;
    q->voice_output[16 + adpcm_voice] = adpcm_update(q, &q->adpcm[adpcm_voice], q->voice_output[16 + adpcm_voice], q->state_counter / 3);
    echo_output = echo_apply(&q->echo, echo_input);
    for (ch = 0; ch < 2; ch++) {
        int32_t wet = (ch == 1) ? echo_output << 14 : 0;
        int32_t dry = (ch == 0) ? echo_output << 14 : 0;
        int32_t output;
        for (i = 0; i < 19; i++) {
            uint16_t pan_index = (uint16_t)(q->voice_pan[i] + ch * PAN_TABLE_CH_OFFSET);
            dry -= q->voice_output[i] * (int16_t)dsp_rom(q, (uint16_t)(pan_index + PAN_TABLE_DRY));
            wet -= q->voice_output[i] * (int16_t)dsp_rom(q, (uint16_t)(pan_index + PAN_TABLE_WET));
        }
        dry = clamp32(dry, -0x1fffffff, 0x1fffffff) << 2;
        wet = clamp32(wet, -0x1fffffff, 0x1fffffff) << 2;
        wet = fir_apply(&q->filter[ch], (int16_t)(wet >> 16));
        if (q->state == STATE_NORMAL2) dry = fir_apply(&q->alt_filter[ch], (int16_t)(dry >> 16));
        output = delay_apply(&q->wet[ch], wet) + delay_apply(&q->dry[ch], dry);
        output = (output + 0x2000) & ~0x3fff;
        q->out[ch] = (int16_t)clamp32(output >> 14, -0x7fff, 0x7fff);
        if (q->delay_update) {
            delay_update(&q->wet[ch]);
            delay_update(&q->dry[ch]);
        }
    }
    q->delay_update = 0;
    q->state_counter++;
    if (q->state_counter > 5) {
        q->state_counter = 0;
        q->state = q->next_state;
    }
}

void qs_sample(qsound_hle_t *q, int16_t *l, int16_t *r) {
    switch (q->state) {
    default:
    case STATE_INIT1:
    case STATE_INIT2: state_init(q); break;
    case STATE_REFRESH1: refresh_1(q); break;
    case STATE_REFRESH2: refresh_2(q); break;
    case STATE_NORMAL1:
    case STATE_NORMAL2: normal_update(q); break;
    }
    *l = q->out[0];
    *r = q->out[1];
}
