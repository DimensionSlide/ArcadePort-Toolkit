/* Atari math boxes (Phase 13). See include/arcadeport/boards/atari_mathbox.h. */
#include "arcadeport/boards/atari_mathbox.h"

#include <string.h>

/* ------------------------------------------------------------ Tempest */

void tempest_mathbox_reset(tempest_mathbox *m) { memset(m, 0, sizeof *m); }

/* Divide step shared by the "rotate and divide" commands: reg[6] counts the
   quotient bits, the numerator is (hi:lo) with the sign handled separately. */
static void tm_divide(tempest_mathbox *m, int16_t lo, int16_t hi) {
    int16_t *r = m->reg;
    int16_t q, num, rem, sign_word = (int16_t)(r[7] ^ hi), step;
    int msb;
    num = hi;
    rem = num;
    if (num >= 0) q = lo;
    else { rem = (int16_t)(-num - 1); q = (int16_t)(-lo - 1); if (q < 0 && (q + 1) < 0) rem++; q++; }
    r[0xc] = (int16_t)(r[7] >= 0 ? r[7] : -r[7]);
    step = r[6];
    do {
        rem = (int16_t)(rem - r[0xc]);
        msb = (q & 0x8000) != 0;
        q = (int16_t)(q << 1);
        if (rem >= 0) q++; else rem = (int16_t)(rem + r[0xc]);
        rem = (int16_t)(rem << 1);
        rem = (int16_t)(rem + msb);
    } while (--step >= 0);
    r[0xd] = rem;
    r[0xe] = sign_word;
    m->result = sign_word >= 0 ? q : -q;
}

void tempest_mathbox_go(tempest_mathbox *m, int offset, uint8_t data) {
    int16_t *r = m->reg;
    int32_t t;
    int16_t q;
    int stage;   /* 0 = full rotate (cmd 0x0b), 1 = from 0x12, 2 = from 0x13 */
#define LOADLO(n) do { r[n] = (int16_t)((r[n] & 0xff00) | data); m->result = r[n]; } while (0)
#define LOADHI(n) do { r[n] = (int16_t)((r[n] & 0x00ff) | (data << 8)); m->result = r[n]; } while (0)
    switch (offset & 0x1f) {
    case 0x00: LOADLO(0); return;
    case 0x01: LOADHI(0); return;
    case 0x02: LOADLO(1); return;
    case 0x03: LOADHI(1); return;
    case 0x04: LOADLO(2); return;
    case 0x05: LOADHI(2); return;
    case 0x06: LOADLO(3); return;
    case 0x07: LOADHI(3); return;
    case 0x08: LOADLO(4); return;
    case 0x09: LOADHI(4); return;
    case 0x0a: LOADLO(5); return;
    case 0x0c: r[6] = data; m->result = r[6]; return;
    case 0x15: LOADLO(7); return;
    case 0x16: LOADHI(7); return;
    case 0x1a: LOADLO(8); return;
    case 0x1b: LOADHI(8); return;
    case 0x0d: LOADLO(0xa); return;
    case 0x0e: LOADHI(0xa); return;
    case 0x0f: LOADLO(0xb); return;
    case 0x10: LOADHI(0xb); return;
    case 0x17: m->result = r[7]; return;
    case 0x19: m->result = r[8]; return;
    case 0x18: m->result = r[9]; return;
    case 0x0b:                                   /* rotate: x' = x*cos - y*sin + cx, y' = ... */
        r[5] = (int16_t)((r[5] & 0x00ff) | (data << 8));
        r[0xf] = (int16_t)0xffff;
        r[4] = (int16_t)(r[4] - r[2]);
        r[5] = (int16_t)(r[5] - r[3]);
        stage = 0;
        break;
    case 0x11:                                   /* same, without the centre offset */
        r[5] = (int16_t)((r[5] & 0x00ff) | (data << 8));
        r[0xf] = 0;
        stage = 0;
        break;
    case 0x12: stage = 1; break;
    case 0x13: tm_divide(m, r[9], r[8]); return;
    case 0x14: tm_divide(m, r[0xa], r[0xb]); return;
    case 0x1c:                                   /* window test: binary search for the clip point */
        r[5] = (int16_t)((r[5] & 0x00ff) | (data << 8));
        do {
            r[0xe] = (int16_t)((r[4] + r[7]) >> 1);
            r[0xf] = (int16_t)((r[5] + r[8]) >> 1);
            if (r[0xb] < r[0xe] && r[0xf] < r[0xe] && (r[0xe] + r[0xf]) >= 0) { r[7] = r[0xe]; r[8] = r[0xf]; }
            else { r[4] = r[0xe]; r[5] = r[0xf]; }
        } while (--r[6] >= 0);
        m->result = r[8];
        return;
    case 0x1d:                                   /* distance: max + 3/8 min of |dx|, |dy| */
        r[3] = (int16_t)((r[3] & 0x00ff) | (data << 8));
        r[2] = (int16_t)(r[2] - r[0]); if (r[2] < 0) r[2] = (int16_t)-r[2];
        r[3] = (int16_t)(r[3] - r[1]); if (r[3] < 0) r[3] = (int16_t)-r[3];
        /* fall into 0x1e */
        /* fallthrough */
    case 0x1e:
        if (r[3] >= r[2]) { r[0xc] = r[2]; r[0xd] = r[3]; } else { r[0xd] = r[2]; r[0xc] = r[3]; }
        r[0xc] = (int16_t)(r[0xc] >> 2);
        r[0xd] = (int16_t)(r[0xd] + r[0xc]);
        r[0xc] = (int16_t)(r[0xc] >> 1);
        r[0xd] = (int16_t)(r[0xc] + r[0xd]);
        m->result = r[0xd];
        return;
    default: return;                             /* 0x1f: self-test, no result */
    }
    if (stage == 0) {
        /* first half: new x */
        t = (int32_t)r[0] * (int32_t)r[4];
        r[0xc] = (int16_t)(t >> 16);
        r[0xe] = (int16_t)(t & 0xffff);
        t = (int32_t)(-r[1]) * (int32_t)r[5];
        r[7] = (int16_t)(t >> 16);
        q = (int16_t)(t & 0xffff);
        r[7] = (int16_t)(r[7] + r[0xc]);
        r[0xe] = (int16_t)((r[0xe] >> 1) & 0x7fff);
        r[0xc] = (int16_t)((q >> 1) & 0x7fff);
        q = (int16_t)(r[0xc] + r[0xe]);
        if (q < 0) r[7]++;
        m->result = r[7];
        if (r[0xf] < 0) return;
        r[7] = (int16_t)(r[7] + r[2]);
    }
    if (stage <= 1) {
        /* second half: new y */
        t = (int32_t)r[1] * (int32_t)r[4];
        r[0xc] = (int16_t)(t >> 16);
        r[9] = (int16_t)(t & 0xffff);
        t = (int32_t)r[0] * (int32_t)r[5];
        r[8] = (int16_t)(t >> 16);
        q = (int16_t)(t & 0xffff);
        r[8] = (int16_t)(r[8] + r[0xc]);
        r[9] = (int16_t)((r[9] >> 1) & 0x7fff);
        r[0xc] = (int16_t)((q >> 1) & 0x7fff);
        r[9] = (int16_t)(r[9] + r[0xc]);
        if (r[9] < 0) r[8]++;
        r[9] = (int16_t)(r[9] << 1);
        m->result = r[8];
        if (r[0xf] < 0) return;
        r[8] = (int16_t)(r[8] + r[3]);
        r[9] = (int16_t)(r[9] & 0xff00);
        tm_divide(m, r[9], r[8]);
    }
#undef LOADLO
#undef LOADHI
}

/* ------------------------------------------------------------ Star Wars */

enum { MP_LAC = 0x01, MP_READ = 0x02, MP_HALT = 0x04, MP_INCBIC = 0x08, MP_CLRACC = 0x10, MP_LDC = 0x20, MP_LDB = 0x40, MP_LDA = 0x80 };

void sw_matrix_init(sw_matrix *m, const uint8_t *p0, const uint8_t *p1, const uint8_t *p2, const uint8_t *p3) {
    int i;
    memset(m, 0, sizeof *m);
    for (i = 0; i < 1024; i++) {
        int v = (p3[i] & 0x0f) | ((p2[i] << 4) & 0xf0) | ((p1[i] << 8) & 0xf00) | ((p0[i] << 12) & 0xf000);
        m->strobe[i] = (uint8_t)((v >> 8) & 0xff);
        m->mask[i] = (uint8_t)(v & 0x7f);
        m->am[i] = (uint8_t)((v >> 7) & 1);
    }
    m->prng = 1;
}

void sw_matrix_reset(sw_matrix *m) {
    m->mpa = m->bic = 0;
    m->run_until = 0;
}

int sw_matrix_busy(const sw_matrix *m, uint64_t now) { return now < m->run_until; }

static void sw_run(sw_matrix *m, uint64_t now) {
    int stop = 100000;
    uint64_t t = 0;
    while (stop > 0) {
        int strobe = m->strobe[m->mpa], ma, word;
        t += 5;
        if (m->am[m->mpa] == 0) ma = (m->mask[m->mpa] & 3) | ((m->bic & 0x1ff) << 2);
        else ma = m->mask[m->mpa];
        word = ((m->ram[(ma << 1) & 0xfff] << 8) | m->ram[((ma << 1) + 1) & 0xfff]) & 0xffff;
        if (strobe & MP_CLRACC) m->acc = 0;
        if (strobe & MP_LAC) m->acc = (int32_t)((uint32_t)word << 16);
        if (strobe & MP_READ) {
            m->ram[((ma << 1) + 1) & 0xfff] = (uint8_t)((m->acc >> 16) & 0xff);
            m->ram[(ma << 1) & 0xfff] = (uint8_t)((m->acc >> 24) & 0xff);
        }
        if (strobe & MP_HALT) stop = 0;
        if (strobe & MP_INCBIC) m->bic = (m->bic + 1) & 0x1ff;
        if (strobe & MP_LDC) {
            m->c = (int16_t)word;
            /* serial subtractor / multiplier: acc += (a - b) * c */
            m->acc += (int32_t)((((int64_t)((int32_t)m->a - (int32_t)m->b) * 2) * m->c) * 2);
            m->a = (m->a & 0x8000) ? (int16_t)0xffff : 0;
            m->b = (m->b & 0x8000) ? (int16_t)0xffff : 0;
            t += 33;
        }
        if (strobe & MP_LDB) m->b = (int16_t)word;
        if (strobe & MP_LDA) m->a = (int16_t)word;
        m->mpa = (m->mpa & 0x300) | ((m->mpa + 1) & 0xff);
        stop--;
    }
    m->run_until = now + t;
}

void sw_matrix_write(sw_matrix *m, int offset, uint8_t d, uint64_t now) {
    int i;
    switch (offset & 7) {
    case 0: m->mpa = d << 2; sw_run(m, now); break;
    case 1: m->bic = (m->bic & 0xff) | ((d & 1) << 8); break;
    case 2: m->bic = (m->bic & 0x100) | d; break;
    case 4: m->divisor = (uint16_t)((m->divisor & 0xff) | (d << 8)); m->dvd_shift = m->dividend; m->quotient = 0; break;
    case 5:
        m->divisor = (uint16_t)((m->divisor & 0xff00) | d);
        for (i = 1; i < 16; i++) {
            m->quotient = (uint16_t)(m->quotient << 1);
            if (((int32_t)m->dvd_shift + (m->divisor ^ 0xffff) + 1) & 0x10000) {
                m->quotient |= 1;
                m->dvd_shift = (uint16_t)((m->dvd_shift + (m->divisor ^ 0xffff) + 1) << 1);
            } else m->dvd_shift = (uint16_t)(m->dvd_shift << 1);
        }
        break;
    case 6: m->dividend = (uint16_t)((m->dividend & 0xff) | (d << 8)); break;
    case 7: m->dividend = (uint16_t)((m->dividend & 0xff00) | d); break;
    default: break;
    }
}

uint8_t sw_matrix_read(sw_matrix *m, int offset) {
    switch (offset & 7) {
    case 0: return (uint8_t)(m->quotient >> 8);
    case 1: return (uint8_t)(m->quotient & 0xff);
    case 3:
        /* 23-bit LFSR clocked once per read here (taps 5 and 23, feedback inverted) */
        { uint32_t fb = (((m->prng >> 4) ^ (m->prng >> 22)) & 1) ^ 1;
          m->prng = ((m->prng << 1) | fb) & 0x7fffff; }
        return (uint8_t)((m->prng >> 8) & 0xff);
    default: return 0;
    }
}
