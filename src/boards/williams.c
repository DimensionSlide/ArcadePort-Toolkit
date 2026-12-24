/* Williams Gen-1 board (Phase 12): Defender, Joust, Robotron: 2084. See williams.h. */
#include "arcadeport/boards/williams.h"
#include "arcadeport/m6800.h"
#include "arcadeport/m6809.h"

#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

typedef struct wm_rom { const char *name; uint8_t region; uint16_t addr, size; uint32_t crc; } wm_rom;
typedef struct wm_set { const char *set, *parent, *title; int kind; int first, count; } wm_set;
#include "williams_sets.inc"

enum { RG_MAIN = 0, RG_BANK = 1, RG_SND = 2 };
enum { LINES = 260, LINE_CYC = 64, FRAME_CYC = LINES * LINE_CYC, VIS_Y0 = 7, VIS_Y1 = 247 };
#define SND_NUM 89488625ull /* sound CPU cycles per 100,000,000 main cycles (3.579545 MHz / 4 / 1 MHz) */
#define AQ 16384

typedef struct wm_pia {
    uint8_t ora, ddra, cra, orb, ddrb, crb;
    uint8_t ca1, cb1;       /* input pin levels */
    uint8_t fa1, fa2, fb1, fb2; /* interrupt flags */
} wm_pia;

struct williams {
    int id;
    const wm_set *set;
    int kind;
    m6809 cpu;
    m6800 snd;
    wm_pia pia[3];
    uint8_t rom[0x10000];
    uint8_t bank[0x7000];
    uint8_t srom[0x10000];
    uint8_t ram[0xc000];
    uint8_t sram[0x100];
    uint8_t pal[16];
    uint32_t rgb[16];
    uint8_t cmos[0x400];
    int cmos_valid;
    int romsel;            /* Joust / Robotron: 1 = ROM visible at $0000-$8FFF */
    int dbank;             /* Defender: 0 = I/O, 1-7 = ROM bank */
    uint8_t blt[8];
    unsigned long blits, dac_writes, coin_edges;
    int coin_prev;
    /* video / timing */
    int64_t next_line;     /* absolute line counter of the next line boundary */
    int line;              /* current line within the frame (0..259) */
    int drawn;             /* first row not yet drawn this frame */
    uint32_t pix[WILLIAMS_W * WILLIAMS_H];
    /* inputs */
    uint8_t in0, in1, in2, inp[2];
    /* sound */
    uint64_t snd_done;     /* sound CPU cycles executed */
    int audio_rate;
    double dac_t, dac_next, dac_acc, dac_level, hp_x, hp_y;
    int dac_val;
    int16_t aq[AQ];
    unsigned ard, awr;
    int loaded;
    unsigned long frames;
    char log[2048];
};

static const wm_set *setp(int id) { return williams_is_machine(id) ? &wm_sets[id - WILLIAMS_FIRST] : NULL; }
int williams_set_count(void) { return WM_NSETS; }
int williams_is_machine(int id) { return id >= WILLIAMS_FIRST && id < WILLIAMS_FIRST + WM_NSETS; }
const char *williams_set_name(williams_machine m) { const wm_set *s = setp(m); return s ? s->set : ""; }
const char *williams_parent_name(williams_machine m) { const wm_set *s = setp(m); return s ? s->parent : ""; }
const char *williams_title(williams_machine m) { const wm_set *s = setp(m); return s ? s->title : ""; }
int williams_kind(williams_machine m) { const wm_set *s = setp(m); return s ? s->kind : 0; }
int williams_machine_by_set(const char *name) {
    int i;
    if (!name) return 0;
    for (i = 0; i < WM_NSETS; i++)
        if (strcmp(wm_sets[i].set, name) == 0) return WILLIAMS_FIRST + i;
    return 0;
}

static void blog(williams_t *b, const char *f, ...) {
    size_t n = strlen(b->log);
    va_list ap;
    if (n + 2 >= sizeof b->log) return;
    va_start(ap, f);
    vsnprintf(b->log + n, sizeof b->log - n, f, ap);
    va_end(ap);
}
const char *williams_load_log(const williams_t *b) { return b->log; }

/* ------------------------------------------------------------ zip */

static uint16_t ru16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t ru32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

typedef struct zent { uint32_t crc, size, csize, local; uint16_t method, flags; } zent;

static int zip_list(const uint8_t *zip, size_t n, zent **out, int *count) {
    size_t i;
    const uint8_t *eocd = NULL;
    uint32_t cd;
    uint16_t entries, e;
    zent *list;
    int k = 0;
    if (!zip || n < 22) return -1;
    for (i = n - 22 + 1; i-- > 0 && n - i <= 22 + 65535;)
        if (ru32(zip + i) == 0x06054b50u) { eocd = zip + i; break; }
    if (!eocd) return -1;
    entries = ru16(eocd + 10);
    cd = ru32(eocd + 16);
    list = (zent *)calloc(entries ? entries : 1, sizeof *list);
    if (!list) return -1;
    for (e = 0; e < entries; e++) {
        uint16_t nl, xl, cl;
        const uint8_t *h;
        if ((uint64_t)cd + 46 > n) break;
        h = zip + cd;
        if (ru32(h) != 0x02014b50u) break;
        nl = ru16(h + 28); xl = ru16(h + 30); cl = ru16(h + 32);
        if ((uint64_t)cd + 46 + nl > n) break;
        if (!(nl && h[46 + nl - 1] == '/')) {
            list[k].flags = ru16(h + 8);
            list[k].method = ru16(h + 10);
            list[k].crc = ru32(h + 16);
            list[k].csize = ru32(h + 20);
            list[k].size = ru32(h + 24);
            list[k].local = ru32(h + 42);
            k++;
        }
        cd += 46u + nl + xl + cl;
    }
    *out = list;
    *count = k;
    return 0;
}

static const zent *zip_find(const zent *l, int n, uint32_t crc, uint32_t size) {
    int i;
    for (i = 0; i < n; i++)
        if (l[i].crc == crc && l[i].size == size && !(l[i].flags & 1)) return &l[i];
    return NULL;
}

static int inflate_raw(const uint8_t *src, size_t sn, uint8_t *dst, size_t dn) {
    z_stream z;
    int rc;
    memset(&z, 0, sizeof z);
    if (inflateInit2(&z, -MAX_WBITS) != Z_OK) return -1;
    z.next_in = (Bytef *)src; z.avail_in = (uInt)sn;
    z.next_out = dst; z.avail_out = (uInt)dn;
    rc = inflate(&z, Z_FINISH);
    inflateEnd(&z);
    return (rc == Z_STREAM_END && z.total_out == dn) ? 0 : -1;
}

static int set_present(const wm_set *s, const zent *l, int n) {
    int i;
    for (i = 0; i < s->count; i++) {
        const wm_rom *r = &wm_roms[s->first + i];
        if (!zip_find(l, n, r->crc, r->size)) return 0;
    }
    return s->count > 0;
}

int williams_zip_set_ok(williams_machine id, const uint8_t *zip, size_t zn) {
    zent *l = NULL;
    int n = 0, ok;
    if (!williams_is_machine(id) || zip_list(zip, zn, &l, &n) != 0) return 0;
    ok = set_present(setp(id), l, n);
    free(l);
    return ok;
}

int williams_zip_variants(const uint8_t *zip, size_t zn, int *ids, int max) {
    zent *l = NULL;
    int n = 0, i, k = 0;
    if (zip_list(zip, zn, &l, &n) != 0) return 0;
    for (i = 0; i < WM_NSETS && k < max; i++)
        if (set_present(&wm_sets[i], l, n)) ids[k++] = WILLIAMS_FIRST + i;
    free(l);
    return k;
}

/* ------------------------------------------------------------ 6821 PIA */

static void pia_reset(wm_pia *p) { memset(p, 0, sizeof *p); }
static int pia_irq(const wm_pia *p) {
    return ((p->fa1 && (p->cra & 1)) || (p->fa2 && !(p->cra & 0x20) && (p->cra & 8)) ||
            (p->fb1 && (p->crb & 1)) || (p->fb2 && !(p->crb & 0x20) && (p->crb & 8)));
}
static void pia_ca1(wm_pia *p, int lvl) {
    lvl = lvl != 0;
    if (lvl != p->ca1) { if ((p->cra & 2) ? lvl : !lvl) p->fa1 = 1; p->ca1 = (uint8_t)lvl; }
}
static void pia_cb1(wm_pia *p, int lvl) {
    lvl = lvl != 0;
    if (lvl != p->cb1) { if ((p->crb & 2) ? lvl : !lvl) p->fb1 = 1; p->cb1 = (uint8_t)lvl; }
}
/* CB2 / CA2 output level (manual mode; strobe modes idle high) */
static int pia_cb2(const wm_pia *p) { return (p->crb & 0x20) ? ((p->crb & 0x10) ? ((p->crb >> 3) & 1) : 1) : 0; }

/* ------------------------------------------------------------ audio / sound CPU */

static void audio_push(williams_t *b, double level) {
    /* one output sample from the box-filtered DAC level, with a DC blocker */
    double x = level, y = x - b->hp_x + 0.9995 * b->hp_y;
    int v;
    b->hp_x = x; b->hp_y = y;
    v = (int)(y * 12000.0); /* worst case (a full-scale step through the DC blocker) is about 2x: 24000, no clipping */
    if (v > 32767) v = 32767;
    if (v < -32768) v = -32768;
    b->aq[b->awr++ & (AQ - 1)] = (int16_t)v;
}

/* DAC level changes to val at time t (main cycles = microseconds). */
static void dac_advance(williams_t *b, double t) {
    double step = 1000000.0 / (double)b->audio_rate;
    if (t < b->dac_t) t = b->dac_t;
    while (b->dac_next <= t) {
        b->dac_acc += b->dac_level * (b->dac_next - b->dac_t);
        audio_push(b, b->dac_acc / step);
        b->dac_acc = 0;
        b->dac_t = b->dac_next;
        b->dac_next += step;
    }
    b->dac_acc += b->dac_level * (t - b->dac_t);
    b->dac_t = t;
}
static void dac_event(williams_t *b, double t, int val) {
    dac_advance(b, t);
    b->dac_level = ((double)val - 128.0) / 128.0;
    b->dac_val = val;
    b->dac_writes++;
}

void williams_set_audio_rate(williams_t *b, int rate) {
    if (rate < 8000 || rate > 192000) rate = 44100;
    b->audio_rate = rate;
    b->dac_next = b->dac_t + 1000000.0 / (double)rate;
    b->dac_acc = 0;
}

static double snd_time(const williams_t *b) { return (double)b->snd.cycles * 100000000.0 / (double)SND_NUM; }

/* pia 2 (sound board): port A out -> DAC, port B in <- command bus, CB1 <- command strobe */
static uint8_t snd_pia_cmd(const williams_t *b) { return (uint8_t)(b->pia[1].orb | (uint8_t)~b->pia[1].ddrb | 0xc0); }

static uint8_t pia_read(williams_t *b, int idx, int reg);
static void pia_write(williams_t *b, int idx, int reg, uint8_t v);

static uint8_t snd_read(void *ctx, uint16_t a) {
    williams_t *b = (williams_t *)ctx;
    if ((a & 0x7ffc) == 0x0400) return pia_read(b, 2, a & 3);
    if (a >= 0xb000) return b->srom[a];
    if (a < (b->kind == WILLIAMS_DEFENDER ? 0x80 : 0x100)) return b->sram[a];
    return 0;
}
static void snd_write(void *ctx, uint16_t a, uint8_t v) {
    williams_t *b = (williams_t *)ctx;
    if ((a & 0x7ffc) == 0x0400) { pia_write(b, 2, a & 3, v); return; }
    if (a < (b->kind == WILLIAMS_DEFENDER ? 0x80 : 0x100)) b->sram[a] = v;
}

static void snd_run(williams_t *b, int64_t main_now) {
    uint64_t target;
    if (!b->loaded) return;
    target = (uint64_t)main_now * SND_NUM / 100000000ull;
    while (b->snd.cycles < target) {
        b->snd.irq = pia_irq(&b->pia[2]);
        m6800_step(&b->snd);
    }
}

/* ------------------------------------------------------------ main bus */

static uint8_t in_a(williams_t *b, int idx) {
    if (idx == 0) {
        if (b->kind == WILLIAMS_JOUST) return (uint8_t)(b->in0 | b->inp[pia_cb2(&b->pia[0]) ? 0 : 1]);
        return b->in0;
    }
    if (idx == 1) return b->in2;
    return 0;
}
static uint8_t in_b(williams_t *b, int idx) {
    if (idx == 0) return b->kind == WILLIAMS_JOUST ? 0 : b->in1;
    if (idx == 2) return snd_pia_cmd(b);
    return 0;
}

static void snd_cmd_changed(williams_t *b) {
    uint8_t cmd = snd_pia_cmd(b);
    snd_run(b, (int64_t)b->cpu.cycles);
    pia_cb1(&b->pia[2], (cmd & 0x3f) != 0x3f);
}

static uint8_t pia_read(williams_t *b, int idx, int reg) {
    wm_pia *p = &b->pia[idx];
    uint8_t v;
    switch (reg & 3) {
    case 0:
        if (!(p->cra & 4)) return p->ddra;
        v = (uint8_t)((p->ora & p->ddra) | (in_a(b, idx) & ~p->ddra));
        p->fa1 = p->fa2 = 0;
        return v;
    case 1: return (uint8_t)((p->cra & 0x3f) | (p->fa1 ? 0x80 : 0) | ((p->fa2 && !(p->cra & 0x20)) ? 0x40 : 0));
    case 2:
        if (!(p->crb & 4)) return p->ddrb;
        v = (uint8_t)((p->orb & p->ddrb) | (in_b(b, idx) & ~p->ddrb));
        p->fb1 = p->fb2 = 0;
        return v;
    default: return (uint8_t)((p->crb & 0x3f) | (p->fb1 ? 0x80 : 0) | ((p->fb2 && !(p->crb & 0x20)) ? 0x40 : 0));
    }
}

static void pia_write(williams_t *b, int idx, int reg, uint8_t v) {
    wm_pia *p = &b->pia[idx];
    switch (reg & 3) {
    case 0:
        if (!(p->cra & 4)) p->ddra = v; else p->ora = v;
        if (idx == 2) {
            dac_event(b, snd_time(b), (uint8_t)(p->ora & p->ddra));
        }
        break;
    case 1: p->cra = (uint8_t)(v & 0x3f); break;
    case 2:
        if (!(p->crb & 4)) p->ddrb = v; else p->orb = v;
        if (idx == 1) snd_cmd_changed(b);
        break;
    default: p->crb = (uint8_t)(v & 0x3f); break;
    }
}

static uint8_t rom_read(const williams_t *b, uint16_t a) { return b->rom[a]; }

static uint8_t io_read(williams_t *b, uint16_t a) {
    if (b->kind == WILLIAMS_DEFENDER) {
        switch (a & 0xfc00) {
        case 0xc400: return a < 0xc500 ? (uint8_t)(b->cmos[a & 0xff] | 0xf0) : 0xff;
        case 0xc800: return (uint8_t)(b->line & 0xfc);
        case 0xcc00: return (a & 4) ? pia_read(b, 0, a & 3) : pia_read(b, 1, a & 3);
        default: return 0xff;
        }
    }
    if (a >= 0xcc00) return (uint8_t)(b->cmos[a & 0x3ff] | 0xf0);
    if ((a & 0xff00) == 0xc800) { int r = a & 0x0f; if (r >= 4 && r <= 7) return pia_read(b, 0, r & 3); if (r >= 12) return pia_read(b, 1, r & 3); return 0xff; }
    if ((a & 0xff00) == 0xcb00) return (uint8_t)(b->line & 0xfc);
    return 0xff;
}

static uint8_t main_read(void *ctx, uint16_t a) {
    williams_t *b = (williams_t *)ctx;
    if (b->kind == WILLIAMS_DEFENDER) {
        if (a < 0xc000) return b->ram[a];
        if (a < 0xd000) {
            switch (b->dbank) {
            case 0: return io_read(b, a);
            case 7: return b->bank[0x6000 + (a & 0xfff)];
            default: return b->bank[(b->dbank - 1) * 0x1000 + (a & 0xfff)];
            }
        }
        return rom_read(b, a);
    }
    if (a < 0x9000) return b->romsel ? rom_read(b, a) : b->ram[a];
    if (a < 0xc000) return b->ram[a];
    if (a < 0xd000) return io_read(b, a);
    return rom_read(b, a);
}

static void render_to(williams_t *b, int upto);

static void set_pal(williams_t *b, int i, uint8_t v) {
    static double wr[3], wg[3], wb[2];
    static int init;
    int r, g, bl;
    if (!init) {
        double sr = 1.0 / 1200 + 1.0 / 560 + 1.0 / 330, sb = 1.0 / 560 + 1.0 / 330;
        wr[0] = 255.0 / sr / 1200; wr[1] = 255.0 / sr / 560; wr[2] = 255.0 / sr / 330;
        wg[0] = wr[0]; wg[1] = wr[1]; wg[2] = wr[2];
        wb[0] = 255.0 / sb / 560; wb[1] = 255.0 / sb / 330;
        init = 1;
    }
    b->pal[i] = v;
    r = (int)(wr[0] * (v & 1) + wr[1] * ((v >> 1) & 1) + wr[2] * ((v >> 2) & 1) + 0.5);
    g = (int)(wg[0] * ((v >> 3) & 1) + wg[1] * ((v >> 4) & 1) + wg[2] * ((v >> 5) & 1) + 0.5);
    bl = (int)(wb[0] * ((v >> 6) & 1) + wb[1] * ((v >> 7) & 1) + 0.5);
    b->rgb[i] = 0xff000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
}

/* ---- SC1 blitter ($CA00-$CA07) */
static void blit_px(williams_t *b, uint16_t dst, int src, int ctl, int solid) {
    int cur, keep = 0xff, out;
    if (dst >= 0xc000) return;
    cur = b->ram[dst];
    if (!(ctl & 0x80) && (!(ctl & 0x08) || (src & 0xf0))) keep &= 0x0f;   /* write the left pixel */
    if (!(ctl & 0x40) && (!(ctl & 0x08) || (src & 0x0f))) keep &= 0xf0;   /* write the right pixel */
    out = (cur & keep) | ((ctl & 0x10 ? solid : src) & ~keep & 0xff);
    b->ram[dst] = (uint8_t)out;
}

static void do_blit(williams_t *b, int ctl) {
    int sstart = (b->blt[2] << 8) | b->blt[3], dstart = (b->blt[4] << 8) | b->blt[5];
    int w = b->blt[6] ^ 4, h = b->blt[7] ^ 4, i, j;
    int sxadv, syadv, dxadv, dyadv, solid = b->blt[1];
    if (w == 0) w = 1;
    if (h == 0) h = 1;
    if (w == 255) w = 256;
    if (h == 255) h = 256;
    sxadv = (ctl & 1) ? 0x100 : 1;
    syadv = (ctl & 1) ? 1 : w;
    dxadv = (ctl & 2) ? 0x100 : 1;
    dyadv = (ctl & 2) ? 1 : w;
    b->blits++;
#ifdef WM_TRACE
    if (b->blits < 40) fprintf(stderr, "BLIT ctl=%02x solid=%02x src=%04x dst=%04x w=%02x h=%02x\n", ctl, b->blt[1], sstart, dstart, b->blt[6], b->blt[7]);
#endif
    for (i = 0; i < h; i++, sstart += syadv, dstart += dyadv) {
        int src = sstart & 0xffff, dst = dstart & 0xffff, prev = 0;
        for (j = 0; j < w; j++, src = (src + sxadv) & 0xffff, dst = (dst + dxadv) & 0xffff) {
            int pd = main_read(b, (uint16_t)src);
            if (ctl & 0x20) { pd = ((prev << 8) | pd); prev = pd & 0xff; pd = (pd >> 4) & 0xff; }
            blit_px(b, (uint16_t)dst, pd, ctl, solid);
        }
    }
    b->cpu.cycles += (uint64_t)((4 + w * h * ((ctl & 4) ? 2 : 1) + 3) / 4);
}

static void main_write(void *ctx, uint16_t a, uint8_t v) {
    williams_t *b = (williams_t *)ctx;
    if (a < 0xc000) { b->ram[a] = v; return; }
    if (a >= 0xd000) {
        if (b->kind == WILLIAMS_DEFENDER && a < 0xe000) b->dbank = v & 7;
        return;
    }
    if (b->kind == WILLIAMS_DEFENDER) {
        if (b->dbank != 0) return;
        if (a < 0xc400) { if (a != 0xc3fc) set_pal(b, a & 15, v); return; }       /* $C3FC = watchdog */
        if (a < 0xc500) { b->cmos[a & 0xff] = (uint8_t)(v | 0xf0); return; }
        if ((a & 0xfc00) == 0xcc00) { if (a & 4) pia_write(b, 0, a & 3, v); else pia_write(b, 1, a & 3, v); return; }
        return;
    }
    if (a < 0xc400) { set_pal(b, a & 15, v); return; }
    if ((a & 0xff00) == 0xc800) { int r = a & 0x0f; if (r >= 4 && r <= 7) pia_write(b, 0, r & 3, v); else if (r >= 12) pia_write(b, 1, r & 3, v); return; }
    if ((a & 0xff00) == 0xc900) { b->romsel = v & 1; return; }
    if ((a & 0xff00) == 0xca00) { b->blt[a & 7] = v; if ((a & 7) == 0) do_blit(b, v); return; }
    if (a >= 0xcc00) { b->cmos[a & 0x3ff] = (uint8_t)(v | 0xf0); return; }
}

uint8_t williams_peek(williams_t *b, uint16_t addr) {
    if (addr >= 0xc000 && addr < 0xd000 && (b->kind != WILLIAMS_DEFENDER || b->dbank == 0)) return 0xff; /* no I/O side effects */
    return main_read(b, addr);
}
uint32_t williams_pc(const williams_t *b, int cpu) { return cpu ? b->snd.pc : b->cpu.pc; }
unsigned long williams_frames_run(const williams_t *b) { return b->frames; }
int williams_credits(const williams_t *b) { return (int)b->coin_edges; }
unsigned long williams_dac_writes(const williams_t *b) { return b->dac_writes; }
unsigned long williams_blits(const williams_t *b) { return b->blits; }
williams_machine williams_machine_id(const williams_t *b) { return b->id; }

/* ------------------------------------------------------------ video */

static void render_to(williams_t *b, int upto) {
    int y, x, x0, last = upto < VIS_Y1 ? upto : VIS_Y1;
    if (b->drawn < VIS_Y0) b->drawn = VIS_Y0;
    x0 = b->kind == WILLIAMS_DEFENDER ? 12 : 6;
    for (y = b->drawn; y < last; y++) {
        uint32_t *dst = b->pix + (size_t)(y - VIS_Y0) * WILLIAMS_W;
        for (x = 0; x < WILLIAMS_W; x++) {
            int px = x0 + x;
            uint8_t v = b->ram[(px >> 1) * 256 + y];
            dst[x] = b->rgb[(px & 1) ? (v & 15) : (v >> 4)];
        }
    }
    if (last > b->drawn) b->drawn = last;
}

const uint32_t *williams_pixels(const williams_t *b) { return b->pix; }

/* ------------------------------------------------------------ line events */

static void do_line(williams_t *b, int l) {
    b->line = l;
    if (l == 0) b->drawn = VIS_Y0;
    if (l >= VIS_Y0 && l < VIS_Y1) render_to(b, l + 1);
    if (l < 256 && (l & 31) == 0) {
        pia_cb1(&b->pia[1], (l & 0x20) != 0);
    }
    if (l == 240) pia_ca1(&b->pia[1], 1);
    if (l == 241) pia_ca1(&b->pia[1], 0);
    if (l == VIS_Y1) render_to(b, VIS_Y1);
}

static void run_to(williams_t *b, int64_t target) {
    while ((int64_t)b->cpu.cycles < target) {
        while ((int64_t)b->cpu.cycles >= b->next_line * LINE_CYC) {
            do_line(b, (int)(b->next_line % LINES));
            b->next_line++;
        }
        b->cpu.irq = pia_irq(&b->pia[0]) || pia_irq(&b->pia[1]);
        m6809_step(&b->cpu);
    }
}

void williams_frame(williams_t *b) {
    int64_t end;
    if (!b->loaded) return;
    end = (int64_t)(b->frames + 1) * FRAME_CYC;
    if ((b->in2 & 0x34) && !b->coin_prev) b->coin_edges++;
    b->coin_prev = (b->in2 & 0x34) != 0;
    run_to(b, end);
    snd_run(b, end);
    dac_advance(b, (double)end);
    b->frames++;
}

int williams_audio_avail(const williams_t *b) { return (int)(b->awr - b->ard); }
int williams_audio_take(williams_t *b, int16_t *out, int max) {
    int n = (int)(b->awr - b->ard), i;
    if (n > max) n = max;
    for (i = 0; i < n; i++) out[i] = b->aq[b->ard++ & (AQ - 1)];
    return n;
}
void williams_audio_drop(williams_t *b, int keep) {
    int n = (int)(b->awr - b->ard);
    if (n > keep) b->ard += (unsigned)(n - keep);
}

/* ------------------------------------------------------------ setup */

void williams_set_controls(williams_t *b, const williams_controls *c) {
    uint8_t i0 = 0, i1 = 0, i2 = 0;
    b->inp[0] = b->inp[1] = 0;
    if (b->kind == WILLIAMS_DEFENDER) {
        if (c->btn[0][0]) i0 |= 0x01;
        if (c->right[0]) i0 |= 0x02;
        if (c->btn[0][1]) i0 |= 0x04;
        if (c->btn[0][2]) i0 |= 0x08;
        if (c->start[1]) i0 |= 0x10;
        if (c->start[0]) i0 |= 0x20;
        if (c->left[0]) i0 |= 0x40;
        if (c->down[0]) i0 |= 0x80;
        if (c->up[0]) i1 |= 0x01;
    } else if (b->kind == WILLIAMS_JOUST) {
        int p;
        if (c->start[1]) i0 |= 0x10;
        if (c->start[0]) i0 |= 0x20;
        for (p = 0; p < 2; p++)
            b->inp[p] = (uint8_t)((c->left[p] ? 1 : 0) | (c->right[p] ? 2 : 0) | (c->btn[p][0] ? 4 : 0));
    } else {
        if (c->up[0]) i0 |= 0x01;
        if (c->down[0]) i0 |= 0x02;
        if (c->left[0]) i0 |= 0x04;
        if (c->right[0]) i0 |= 0x08;
        if (c->start[0]) i0 |= 0x10;
        if (c->start[1]) i0 |= 0x20;
        if (c->btn[0][0]) i0 |= 0x40;
        if (c->btn[0][1]) i0 |= 0x80;
        if (c->btn[0][2]) i1 |= 0x01;
        if (c->btn[0][3]) i1 |= 0x02;
    }
    if (c->auto_up) i2 |= 0x01;
    if (c->advance) i2 |= 0x02;
    if (c->coin3) i2 |= 0x04;
    if (c->high_score_reset) i2 |= 0x08;
    if (c->coin[0]) i2 |= 0x10;
    if (c->coin[1]) i2 |= 0x20;
    b->in0 = i0; b->in1 = i1; b->in2 = i2;
}

williams_t *williams_create(williams_machine m) {
    williams_t *b;
    if (!williams_is_machine(m)) return NULL;
    b = (williams_t *)calloc(1, sizeof *b);
    if (!b) return NULL;
    b->id = m;
    b->set = setp(m);
    b->kind = b->set->kind;
    {
        m6809_bus mb = {b, main_read, main_write};
        m6800_bus sb = {b, snd_read, snd_write};
        m6809_init(&b->cpu, &mb);
        m6800_init(&b->snd, &sb);
    }
    b->audio_rate = 44100;
    memset(b->cmos, 0xf0, sizeof b->cmos);
    return b;
}
void williams_destroy(williams_t *b) { free(b); }

void williams_reset(williams_t *b) {
    int i;
    memset(b->ram, 0, sizeof b->ram);
    memset(b->sram, 0, sizeof b->sram);
    memset(b->pix, 0, sizeof b->pix);
    memset(b->blt, 0, sizeof b->blt);
    for (i = 0; i < 3; i++) pia_reset(&b->pia[i]);
    for (i = 0; i < 16; i++) set_pal(b, i, 0);
    b->romsel = 0; b->dbank = 0;
    b->cpu.cycles = 0; b->snd.cycles = 0;
    b->next_line = 0; b->line = 0; b->drawn = VIS_Y0;
    b->frames = 0; b->blits = 0; b->dac_writes = 0; b->coin_edges = 0; b->coin_prev = 0;
    b->dac_t = 0; b->dac_acc = 0; b->dac_level = 0; b->dac_val = 0; b->hp_x = b->hp_y = 0;
    b->ard = b->awr = 0;
    williams_set_audio_rate(b, b->audio_rate);
    b->dac_next = 1000000.0 / (double)b->audio_rate;
    b->in0 = b->in1 = b->in2 = 0; b->inp[0] = b->inp[1] = 0;
    m6809_reset(&b->cpu);
    m6800_reset(&b->snd);
    b->cpu.nmi_armed = 1;
}

size_t williams_nvram_size(const williams_t *b) { return b->kind == WILLIAMS_DEFENDER ? 0x100 : 0x400; }
const uint8_t *williams_nvram(const williams_t *b) { return b->cmos; }
int williams_nvram_valid(const williams_t *b) { return b->cmos_valid; }
int williams_set_nvram(williams_t *b, const uint8_t *data, size_t n) {
    size_t i, want = williams_nvram_size(b);
    if (!data || n != want) return -1;
    for (i = 0; i < n; i++) b->cmos[i] = (uint8_t)(data[i] | 0xf0);
    b->cmos_valid = 1;
    return 0;
}

/* First run with empty CMOS: let the game restore its factory settings
   (it then waits for the Advance switch), press Advance, and cold boot. */
void williams_prime_cmos(williams_t *b) {
    williams_controls c;
    int f;
    if (!b->loaded) return;
    memset(b->cmos, 0xf0, sizeof b->cmos);
    williams_reset(b);
    memset(&c, 0, sizeof c);
    /* The set's own CMOS test waits for Advance at "FACTORY SETTINGS RESTORED";
       how long the ROM check takes differs between sets, so press it again a
       few times (after the first press the game is in attract and ignores it). */
    for (f = 0; f < 1200; f++) {
        c.advance = (f >= 300 && (f - 300) % 150 < 6);
        williams_set_controls(b, &c);
        williams_frame(b);
    }
    b->cmos_valid = 1;
    williams_reset(b);
    b->audio_rate = b->audio_rate ? b->audio_rate : 44100;
}

static int finish_load(williams_t *b) {
    b->loaded = 1;
    williams_reset(b);
    return 0;
}

/* ------------------------------------------------------------ loading */

int williams_load_zip_mem(williams_t *b, const uint8_t *zip, size_t zn, char *err, size_t errlen) {
    zent *l = NULL;
    int n = 0, i, bad = 0;
    const wm_set *s = b->set;
    if (err && errlen) err[0] = 0;
    if (zip_list(zip, zn, &l, &n) != 0) {
        if (err) snprintf(err, errlen, "zip directory is missing");
        return -1;
    }
    b->log[0] = 0;
    blog(b, "zip load %s\n", s->set);
    memset(b->rom, 0, sizeof b->rom); memset(b->bank, 0, sizeof b->bank); memset(b->srom, 0, sizeof b->srom);
    for (i = 0; i < s->count; i++) {
        const wm_rom *r = &wm_roms[s->first + i];
        const zent *e = zip_find(l, n, r->crc, r->size);
        uint8_t *dst, *tmp;
        size_t cap;
        const uint8_t *lh, *payload;
        uint32_t sum;
        switch (r->region) {
        case RG_MAIN: dst = b->rom; cap = sizeof b->rom; break;
        case RG_BANK: dst = b->bank; cap = sizeof b->bank; break;
        default: dst = b->srom; cap = sizeof b->srom; break;
        }
        if (!e) { blog(b, "MISSING %s (crc %08x)\n", r->name, r->crc); bad++; continue; }
        if ((uint64_t)e->local + 30 > zn || r->addr + (size_t)r->size > cap) { blog(b, "MISSING %s\n", r->name); bad++; continue; }
        lh = zip + e->local;
        if (ru32(lh) != 0x04034b50u) { blog(b, "MISSING %s\n", r->name); bad++; continue; }
        payload = lh + 30 + ru16(lh + 26) + ru16(lh + 28);
        if ((uint64_t)(payload - zip) + e->csize > zn) { blog(b, "MISSING %s\n", r->name); bad++; continue; }
        tmp = (uint8_t *)malloc(r->size ? r->size : 1);
        if (!tmp) { free(l); if (err) snprintf(err, errlen, "out of memory"); return -1; }
        if (e->method == 0 && e->csize == e->size) memcpy(tmp, payload, r->size);
        else if (e->method == 8 && inflate_raw(payload, e->csize, tmp, r->size) == 0) { /* ok */ }
        else { blog(b, "MISSING %s (cannot inflate)\n", r->name); bad++; free(tmp); continue; }
        sum = (uint32_t)crc32(0, tmp, r->size);
        if (sum != r->crc) { blog(b, "ROM %s CRC %08x expected %08x MISMATCH\n", r->name, sum, r->crc); bad++; }
        else blog(b, "ROM %s %u bytes CRC %08x ok\n", r->name, (unsigned)r->size, sum);
        memcpy(dst + r->addr, tmp, r->size);
        free(tmp);
    }
    free(l);
    if (bad) {
        if (err) snprintf(err, errlen, "ROM check failed (%d file(s) missing or different from the MAME set)", bad);
        return -1;
    }
    return finish_load(b);
}

int williams_load_zip(williams_t *b, const char *path, char *err, size_t errlen) {
    FILE *f = fopen(path, "rb");
    uint8_t *zip;
    long sz;
    int rc;
    if (!f) { if (err) snprintf(err, errlen, "could not open zip"); return -1; }
    fseek(f, 0, SEEK_END);
    sz = ftell(f);
    rewind(f);
    if (sz < 22 || sz > 256L * 1024 * 1024) { fclose(f); if (err) snprintf(err, errlen, "zip size is not usable"); return -1; }
    zip = (uint8_t *)malloc((size_t)sz);
    if (!zip || fread(zip, 1, (size_t)sz, f) != (size_t)sz) { free(zip); fclose(f); if (err) snprintf(err, errlen, "could not read zip"); return -1; }
    fclose(f);
    rc = williams_load_zip_mem(b, zip, (size_t)sz, err, errlen);
    free(zip);
    return rc;
}

/* gamebin: "APG1", machine id, 3 chunks (name[16], size, bytes) */
static void put32(FILE *f, uint32_t v) {
    uint8_t t[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
    fwrite(t, 1, 4, f);
}
static int get32(FILE *f, uint32_t *v) {
    uint8_t t[4];
    if (fread(t, 1, 4, f) != 4) return -1;
    *v = ru32(t);
    return 0;
}
static int put_chunk(FILE *f, const char *name, const uint8_t *p, uint32_t n) {
    char nm[16];
    memset(nm, 0, sizeof nm);
    strncpy(nm, name, 15);
    if (fwrite(nm, 1, 16, f) != 16) return -1;
    put32(f, n);
    return fwrite(p, 1, n, f) == n ? 0 : -1;
}

int williams_write_gamebin(const williams_t *b, FILE *out) {
    if (!b->loaded) return -1;
    if (fwrite("APG1", 1, 4, out) != 4) return -1;
    put32(out, (uint32_t)b->id);
    put32(out, 3);
    if (put_chunk(out, "main", b->rom, sizeof b->rom)) return -1;
    if (put_chunk(out, "bank", b->bank, sizeof b->bank)) return -1;
    if (put_chunk(out, "sound", b->srom, sizeof b->srom)) return -1;
    return 0;
}

int williams_read_gamebin(williams_t *b, FILE *in) {
    char magic[4], nm[17];
    uint32_t id, n, size, i;
    if (fread(magic, 1, 4, in) != 4 || memcmp(magic, "APG1", 4) != 0) return -1;
    if (get32(in, &id) || get32(in, &n)) return -1;
    if ((int)id != b->id || n != 3) return -1;
    for (i = 0; i < n; i++) {
        uint8_t *dst = NULL;
        uint32_t want = 0;
        if (fread(nm, 1, 16, in) != 16) return -1;
        nm[16] = 0;
        if (get32(in, &size)) return -1;
        if (strcmp(nm, "main") == 0) { dst = b->rom; want = sizeof b->rom; }
        else if (strcmp(nm, "bank") == 0) { dst = b->bank; want = sizeof b->bank; }
        else if (strcmp(nm, "sound") == 0) { dst = b->srom; want = sizeof b->srom; }
        if (!dst || size != want || fread(dst, 1, size, in) != size) return -1;
    }
    b->log[0] = 0;
    blog(b, "Williams board set %s from embedded game image\n", b->set->set);
    return finish_load(b);
}
