#include "arcadeport/boards/leland.h"

#include "arcadeport/ay8910.h"
#include "arcadeport/eeprom93.h"
#include "arcadeport/i186.h"
#include "arcadeport/i186_periph.h"
#include "arcadeport/z80.h"

#include <stdlib.h>
#include <string.h>

enum {
    MASTER_BYTES = 0x40000,
    SLAVE_BYTES_MAX = 0x90000,
    AUDIO_BYTES = 0x100000,
    GFX_BYTES = 0x18000,
    PROM_BYTES = 0x20000,
    VRAM_BYTES = 0x10000,
    SOUND_RAM = 0x4000,
    BATTERY_BYTES = 0x4000,
    MAIN_RAM = 0x1000,
    SLAVE_RAM = 0x1000,
    PAL_BYTES = 1024,
    Z80_FRAME = 90970
};

typedef struct leland_profile {
    leland_machine id;
    int players;
    uint32_t slave_bytes;
    uint8_t video_base[2];
    int nvideo;
    uint8_t io_base[2];
    int nio;
    int pedal_an[3];
    int wheel_port[3]; /* 0 = none, else the port that reads this player */
} leland_profile;

static const leland_profile profiles[] = {
    {LELAND_OFFROAD, 3, 0x80000, {0x00, 0x40}, 2, {0xc0, 0x80}, 2, {0, 1, 2}, {0xf9, 0xfb, 0xf8}},
    {LELAND_OFFROADT, 3, 0x90000, {0x80, 0x00}, 1, {0x40, 0x00}, 1, {0, 1, 2}, {0xf9, 0xfb, 0xf8}},
    {LELAND_OFFROADT2P, 2, 0x90000, {0x80, 0x00}, 1, {0x40, 0x00}, 1, {0, 2, -1}, {0xf9, 0xf8, 0}}
};

struct leland {
    leland_profile profile;
    z80_t master;
    z80_t slave;
    i186_t sound;
    z80_bus master_bus;
    z80_bus slave_bus;
    i186_bus sound_bus;
    uint8_t *master_rom;
    uint8_t *slave_rom;
    uint8_t *audio_rom;
    uint8_t *gfx;
    uint8_t *prom;
    uint8_t *battery;
    uint8_t *main_ram;
    uint8_t *slave_ram;
    uint8_t *sound_ram;
    uint8_t *vram;
    uint8_t palette[PAL_BYTES];
    int palette_on;
    int battery_on;
    int gfxbank;
    uint16_t xscroll, yscroll;
    uint32_t master_bank;
    uint32_t slave_bank;
    uint8_t analog[6];
    uint8_t dial_last_in[3];
    uint8_t dial_last_out[3];
    uint8_t analog_result;
    uint16_t command;
    uint8_t response;
    int response_ready;
    uint8_t sound_reset; /* 1 = held in reset */
    uint8_t dac[8];
    uint8_t dac_vol[8];
    ay8910_t ay[2];
    ee93_t eeprom;
    i186_periph periph;
    int irq_total;
    int pending_vram;
    int pending_off;
    uint8_t pending_data;
    int int_level[2];
    uint8_t dac_control;
    int16_t audio[512];
    int audio_n;
    int audio_r;
    char logmsg[4096];
    int log_len;
    struct {
        uint16_t addr;
        uint8_t latch[2];
    } vram_state[2];
    int scanline;
    int vblank;
    int slave_reset;
    int loaded;
    uint32_t *pixels;
    leland_controls controls;
};

static const leland_profile *profile_of(leland_machine id) {
    int i;
    for (i = 0; i < 3; i++)
        if (profiles[i].id == id) return &profiles[i];
    return &profiles[0];
}

static uint32_t bgr233(uint8_t raw) {
    static const uint8_t pal3[8] = {0, 36, 73, 109, 146, 182, 219, 255};
    static const uint8_t pal2[4] = {0, 85, 170, 255};
    uint8_t r = pal3[raw & 7];
    uint8_t g = pal3[(raw >> 3) & 7];
    uint8_t b = pal2[(raw >> 6) & 3];
    return 0xff000000u | ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
}

static void bank_update(leland_t *b) {
    static const uint32_t banks[] = {0x02000, 0x02000, 0x10000, 0x18000,
                                     0x20000, 0x28000, 0x30000, 0x38000};
    uint32_t base;
    b->battery_on = ((b->master_bank & 7) == 1);
    base = banks[b->master_bank & 7];
    if (base >= MASTER_BYTES) base = banks[0];
    b->master_bank = (b->master_bank & 7u) | (base << 4);
}

static uint32_t master_window_base(const leland_t *b) {
    return b->master_bank >> 4;
}

static uint8_t dial_compute(leland_t *b, int index, uint8_t now) {
    int delta = (int)now - (int)b->dial_last_in[index];
    uint8_t result = (uint8_t)(b->dial_last_out[index] & 0x80);
    b->dial_last_in[index] = now;
    if (delta > 0x80) delta -= 0x100;
    else if (delta < -0x80) delta += 0x100;
    if (delta < 0) {
        result = 0x80;
        delta = -delta;
    } else if (delta > 0) {
        result = 0x00;
    }
    if (delta > 0x1f) delta = 0x1f;
    result = (uint8_t)(result | ((b->dial_last_out[index] + delta) & 0x1f));
    b->dial_last_out[index] = result;
    return result;
}

static void apply_controls(leland_t *b) {
    int i;
    for (i = 0; i < b->profile.players; i++) {
        int an = b->profile.pedal_an[i];
        int delta = b->controls.wheel_delta[i];
        if (an >= 0 && an < 6) {
            int pedal = b->controls.pedal[i];
            if (pedal < 0) pedal = 0;
            if (pedal > 255) pedal = 255;
            b->analog[an] = (uint8_t)pedal;
        }
        if (b->profile.wheel_port[i]) {
            /* The dial source lives in analog[3 + player] for the 3-player
               map. 2-player Track-Pak reads player 2 on the third wheel port. */
            int src = (b->profile.id == LELAND_OFFROADT2P && i == 1) ? 5 : (3 + i);
            int pos = (int)b->analog[src] + delta;
            b->analog[src] = (uint8_t)pos;
        }
    }
}

static uint8_t input_port(leland_t *b, int which) {
    uint8_t v = 0xff;
    int i;
    if (which == 0) {
        if (b->profile.id == LELAND_OFFROADT2P) {
            if (b->controls.start[0]) v = (uint8_t)(v & ~0x01);
            if (b->controls.start[1]) v = (uint8_t)(v & ~0x04);
            if (b->controls.nitro[0]) v = (uint8_t)(v & ~0x10);
            if (b->controls.nitro[1]) v = (uint8_t)(v & ~0x40);
        } else {
            for (i = 0; i < 3; i++)
                if (b->controls.nitro[i]) v = (uint8_t)(v & ~(uint8_t)(0x10 << i));
        }
    } else if (which == 1) {
        if (b->slave.halted || b->slave_reset) v = (uint8_t)(v ^ 0x01);
        if (b->profile.id == LELAND_OFFROADT2P) {
            if (b->controls.coin[1]) v = (uint8_t)(v & ~0x02);
            if (b->controls.coin[0]) v = (uint8_t)(v & ~0x08);
        } else {
            if (b->controls.coin[2]) v = (uint8_t)(v & ~0x02);
            if (b->controls.coin[1]) v = (uint8_t)(v & ~0x04);
            if (b->controls.coin[0]) v = (uint8_t)(v & ~0x08);
        }
    } else if (which == 3) {
        if (ee93_do(&b->eeprom)) v = (uint8_t)(v | 0x01);
        else v = (uint8_t)(v & ~0x01);
        if (b->vblank) v = (uint8_t)(v & ~0x02);
        if (b->controls.service) v = (uint8_t)(v & ~0x08);
    }
    return v;
}

static void master_output(leland_t *b, int offset, uint8_t data) {
    if (offset == 0x09) {
        int was_slave_reset = b->slave_reset;
        b->slave_reset = (data & 0x01) ? 0 : 1;
        b->palette_on = (data & 0x02) ? 1 : 0;
        if ((data & 0x04) == 0) b->slave.nmi = 1;
        b->slave.irq = (data & 0x08) ? 0 : 1;
        ee93_pins(&b->eeprom, (data >> 6) & 1, (data >> 5) & 1, (data >> 4) & 1);
        if (b->slave_reset) {
            z80_reset(&b->slave);
            b->slave.bus = &b->slave_bus;
            b->slave.halted = 1;
        } else if (was_slave_reset) {
            /* Released from reset: a real Z80 starts executing again.
               Without this the slave stayed parked at PC 0000 forever. */
            b->slave.halted = 0;
        }
    } else if (offset == 0x0a) {
        ay8910_address(&b->ay[0], data);
        ay8910_address(&b->ay[1], data);
    } else if (offset == 0x0b) {
        ay8910_data(&b->ay[0], data);
        ay8910_data(&b->ay[1], data);
        if (b->ay[0].latch == 14) {
            b->gfxbank = data;
            b->dac_control = (uint8_t)(data & 3);
        }
    } else if (offset >= 0x0c && offset <= 0x0f) {
        switch (offset - 0x0c) {
        case 0: b->xscroll = (uint16_t)((b->xscroll & 0xff00) | data); break;
        case 1: b->xscroll = (uint16_t)((b->xscroll & 0x00ff) | (data << 8)); break;
        case 2: b->yscroll = (uint16_t)((b->yscroll & 0xff00) | data); break;
        default: b->yscroll = (uint16_t)((b->yscroll & 0x00ff) | (data << 8)); break;
        }
    }
}

static int video_offset(const leland_t *b, uint16_t port) {
    int i;
    for (i = 0; i < b->profile.nvideo; i++) {
        unsigned base = b->profile.video_base[i];
        if (port >= base && port < base + 0x20) return (int)(port - base);
    }
    return -1;
}

static int io_offset(const leland_t *b, uint16_t port) {
    int i;
    for (i = 0; i < b->profile.nio; i++) {
        unsigned base = b->profile.io_base[i];
        if (port >= base && port < base + 0x20) return (int)(port - base);
    }
    return -1;
}

static void video_addr_w(leland_t *b, int which, int offset, uint8_t data) {
    if (offset == 0)
        b->vram_state[which].addr = (uint16_t)((b->vram_state[which].addr & 0xfe00) | ((data << 1) & 0x01fe));
    else
        b->vram_state[which].addr = (uint16_t)(((data << 9) & 0xfe00) | (b->vram_state[which].addr & 0x01fe));
}

static uint8_t vram_read(leland_t *b, int which, int offset) {
    uint16_t addr = b->vram_state[which].addr;
    int inc = (offset >> 2) & 2;
    uint8_t ret = 0;
    switch (offset & 7) {
    case 3:
        ret = b->vram[addr];
        addr = (uint16_t)(addr + (inc & (int)((uint16_t)(addr << 1))));
        addr ^= 1;
        break;
    case 5:
        ret = b->vram[addr | 1];
        addr = (uint16_t)(addr + inc);
        break;
    case 6:
        ret = b->vram[addr & ~1];
        addr = (uint16_t)(addr + inc);
        break;
    default:
        break;
    }
    b->vram_state[which].addr = addr;
    return ret;
}

static void vram_write(leland_t *b, int which, int offset, uint8_t data) {
    uint16_t addr = b->vram_state[which].addr;
    int inc = (offset >> 2) & 2;
    int trans = ((offset >> 4) & which) != 0;
    switch (offset & 7) {
    case 1:
        b->vram[addr & (uint16_t)~1] = b->vram_state[which].latch[0];
        b->vram[addr | 1] = data;
        addr = (uint16_t)(addr + inc);
        break;
    case 2:
        b->vram[addr & (uint16_t)~1] = data;
        b->vram[addr | 1] = b->vram_state[which].latch[1];
        addr = (uint16_t)(addr + inc);
        break;
    case 3:
        if (trans) {
            if ((data & 0xf0) == 0) data = (uint8_t)(data | (b->vram[addr] & 0xf0));
            if ((data & 0x0f) == 0) data = (uint8_t)(data | (b->vram[addr] & 0x0f));
        }
        b->vram[addr] = data;
        addr = (uint16_t)(addr + (inc & (int)((uint16_t)(addr << 1))));
        addr ^= 1;
        break;
    case 5:
        b->vram_state[which].latch[1] = data;
        if (trans) {
            uint8_t old = b->vram[addr | 1];
            if ((data & 0xf0) == 0) data = (uint8_t)(data | (old & 0xf0));
            if ((data & 0x0f) == 0) data = (uint8_t)(data | (old & 0x0f));
        }
        b->vram[addr | 1] = data;
        addr = (uint16_t)(addr + inc);
        break;
    case 6:
        b->vram_state[which].latch[0] = data;
        if (trans) {
            uint8_t old = b->vram[addr & (uint16_t)~1];
            if ((data & 0xf0) == 0) data = (uint8_t)(data | (old & 0xf0));
            if ((data & 0x0f) == 0) data = (uint8_t)(data | (old & 0x0f));
        }
        b->vram[addr & (uint16_t)~1] = data;
        addr = (uint16_t)(addr + inc);
        break;
    default:
        break;
    }
    b->vram_state[which].addr = addr;
}

static uint8_t master_program_r(void *ctx, uint16_t addr) {
    leland_t *b = (leland_t *)ctx;
    if (addr < 0x2000) return b->master_rom[addr];
    if (addr < 0xa000) {
        uint32_t off = master_window_base(b) + (uint32_t)(addr - 0x2000);
        return off < MASTER_BYTES ? b->master_rom[off] : 0xff;
    }
    if (addr < 0xe000) {
        if (b->battery_on) return b->battery[addr - 0xa000];
        return b->master_rom[addr];
    }
    if (addr < 0xf000) return b->main_ram[addr - 0xe000];
    if (b->palette_on && addr < 0xf400) return b->palette[addr - 0xf000];
    return 0xff;
}

static void master_program_w(void *ctx, uint16_t addr, uint8_t value) {
    leland_t *b = (leland_t *)ctx;
    if (addr >= 0xa000 && addr < 0xe000 && b->battery_on) {
        b->battery[addr - 0xa000] = value;
        return;
    }
    if (addr >= 0xe000 && addr < 0xf000) {
        b->main_ram[addr - 0xe000] = value;
        return;
    }
    if (b->palette_on && addr >= 0xf000 && addr < 0xf400) {
        b->palette[addr - 0xf000] = value;
        return;
    }
    if (addr == 0xf800 || addr == 0xf801) video_addr_w(b, 0, addr & 1, value);
}

static uint8_t master_in(void *ctx, uint16_t port) {
    leland_t *b = (leland_t *)ctx;
    int off;
    port = (uint16_t)(port & 0xff);
    off = video_offset(b, port);
    if (off >= 0) return vram_read(b, 0, off);
    off = io_offset(b, port);
    if (off >= 0) {
        if (off == 0x00) return input_port(b, 0);
        if (off == 0x01) return input_port(b, 1);
        if (off == 0x02) {
            b->master.nmi = 0;
            return 0xff;
        }
        if (off == 0x03) return (uint8_t)(ay8910_read(&b->ay[0]) & ay8910_read(&b->ay[1]));
        if (off == 0x10) return input_port(b, 2);
        if (off == 0x11) return input_port(b, 3);
        return 0xff;
    }
    if (port == 0xf2) {
        int n;
        if (!b->response_ready && !b->sound_reset) {
            for (n = 0; n < 32; n++) i186_step(&b->sound);
        }
        b->response_ready = 0;
        return b->response;
    }
    if (port == 0xf8) return dial_compute(b, 2, b->analog[5]);
    if (port == 0xf9) return dial_compute(b, 0, b->analog[3]);
    if (port == 0xfb) return dial_compute(b, 1, b->analog[4]);
    if (port == 0xfd) return b->analog_result;
    if (port == 0xfe || port == 0xff) return 0x00;
    return 0xff;
}

static void master_out(void *ctx, uint16_t port, uint8_t value) {
    leland_t *b = (leland_t *)ctx;
    int off;
    port = (uint16_t)(port & 0xff);
    off = video_offset(b, port);
    if (off >= 0) {
        /* Master video writes land on the next instruction, matching the
           board's latched data port. */
        b->pending_vram = 1;
        b->pending_off = off;
        b->pending_data = value;
        return;
    }
    off = io_offset(b, port);
    if (off >= 0 && off < 0x10) {
        master_output(b, off, value);
        return;
    }
    if (port == 0xf0) {
        int was_reset = b->sound_reset;
        b->master_bank = (b->master_bank & ~7u) | (value & 7u);
        bank_update(b);
        b->sound_reset = (value & 0x80) ? 0 : 1;
        if (was_reset && !b->sound_reset) {
            i186_reset(&b->sound);
            b->sound.bus = &b->sound_bus;
            i186_periph_reset(&b->periph);
            b->int_level[0] = b->int_level[1] = 0;
        }
        if (!b->sound_reset) {
            int level0 = (value & 0x20) ? 1 : 0;
            int level1 = (value & 0x08) ? 1 : 0;
            if (level0 && !b->int_level[0]) i186_request(&b->sound, 0x0c);
            if (level1 && !b->int_level[1]) i186_request(&b->sound, 0x0d);
            b->int_level[0] = level0;
            b->int_level[1] = level1;
        }
        return;
    }
    if (port == 0xf2) {
        b->command = (uint16_t)((b->command & 0xff00) | value);
        return;
    }
    if (port == 0xf4) {
        b->command = (uint16_t)((b->command & 0x00ff) | ((uint16_t)value << 8));
        return;
    }
    if (port == 0xfe) {
        if ((value & 0x0f) < 6) b->analog_result = b->analog[value & 0x0f];
    }
}

static uint8_t slave_program_r(void *ctx, uint16_t addr) {
    leland_t *b = (leland_t *)ctx;
    if (addr < 0x2000) return b->slave_rom[addr];
    if (addr >= 0x4000 && addr < 0xc000) {
        uint32_t off = b->slave_bank + (uint32_t)(addr - 0x4000);
        return off < b->profile.slave_bytes ? b->slave_rom[off] : 0xff;
    }
    if (addr >= 0xe000 && addr < 0xf000) return b->slave_ram[addr - 0xe000];
    if (addr == 0xf802) return (uint8_t)b->scanline;
    return 0xff;
}

static void slave_program_w(void *ctx, uint16_t addr, uint8_t value) {
    leland_t *b = (leland_t *)ctx;
    if (addr >= 0xe000 && addr < 0xf000) {
        b->slave_ram[addr - 0xe000] = value;
        return;
    }
    if (addr == 0xc000) {
        uint32_t base = 0x10000u + 0x8000u * (value & 0x0f);
        if (base >= b->profile.slave_bytes) base = 0x10000;
        b->slave_bank = base;
        return;
    }
    if (addr == 0xf800 || addr == 0xf801) video_addr_w(b, 1, addr & 1, value);
}

static uint8_t slave_in(void *ctx, uint16_t port) {
    leland_t *b = (leland_t *)ctx;
    port = (uint16_t)(port & 0xff);
    if ((port & ~0x40) < 0x20) return vram_read(b, 1, port & 0x1f);
    return 0xff;
}

static void slave_out(void *ctx, uint16_t port, uint8_t value) {
    leland_t *b = (leland_t *)ctx;
    port = (uint16_t)(port & 0xff);
    if ((port & ~0x40) < 0x20) vram_write(b, 1, port & 0x1f, value);
}

static int sound_periph(uint32_t addr, unsigned *index) {
    if (addr < 0x20000 || addr >= 0x20300) return 0;
    *index = (unsigned)((addr - 0x20000) >> 1);
    return 1;
}

static uint16_t sound_periph_r(leland_t *b, unsigned index) {
    unsigned sel = index >> 6;
    if (sel == 0) return 0;
    if (sel == 1) return b->command;
    return 0xffff;
}

static void sound_periph_w(leland_t *b, unsigned index, uint16_t data) {
    if ((index >> 6) == 1) {
        b->response = (uint8_t)data;
        b->response_ready = 1;
    }
}

static uint8_t sound_read(void *ctx, uint32_t addr) {
    leland_t *b = (leland_t *)ctx;
    unsigned index;
    addr &= 0xfffff;
    if (sound_periph(addr, &index)) {
        uint16_t w = sound_periph_r(b, index);
        return (addr & 1) ? (uint8_t)(w >> 8) : (uint8_t)w;
    }
    if (addr < 0x20000) return b->sound_ram[addr & (SOUND_RAM - 1)];
    return b->audio_rom[addr];
}

static void sound_write(void *ctx, uint32_t addr, uint8_t value) {
    leland_t *b = (leland_t *)ctx;
    unsigned index;
    addr &= 0xfffff;
    if (sound_periph(addr, &index)) {
        uint16_t w = sound_periph_r(b, index);
        if (addr & 1) w = (uint16_t)((w & 0x00ff) | ((uint16_t)value << 8));
        else w = (uint16_t)((w & 0xff00) | value);
        sound_periph_w(b, index, w);
        return;
    }
    if (addr < 0x20000) b->sound_ram[addr & (SOUND_RAM - 1)] = value;
}

static void periph_byte(leland_t *b, uint16_t port, int write, uint8_t *value) {
    unsigned index = (unsigned)((port & 0xff) >> 1);
    uint16_t word = i186_periph_read(&b->periph, index);
    if (!write) {
        *value = (port & 1) ? (uint8_t)(word >> 8) : (uint8_t)word;
        return;
    }
    if (port & 1) word = (uint16_t)((word & 0x00ff) | ((uint16_t)(*value) << 8));
    else word = (uint16_t)((word & 0xff00) | *value);
    i186_periph_write(&b->periph, index, word);
}

static uint8_t sound_in(void *ctx, uint16_t port) {
    leland_t *b = (leland_t *)ctx;
    uint8_t value = 0xff;
    if ((port & 0xff00) == 0xff00) periph_byte(b, port, 0, &value);
    return value;
}

static void dma_step(leland_t *b, int channel) {
    unsigned base = channel ? I186_DMA1_SRC_LO : I186_DMA0_SRC_LO;
    uint16_t ctrl = i186_periph_read(&b->periph, base + 5);
    uint16_t count = i186_periph_read(&b->periph, base + 4);
    uint32_t src;
    uint8_t sample;
    if ((ctrl & 0x0002) == 0 || count == 0) return;
    src = i186_periph_read(&b->periph, base) | ((uint32_t)i186_periph_read(&b->periph, base + 1) << 16);
    sample = sound_read(b, src & 0xfffff);
    b->dac[channel & 7] = sample;
    if (ctrl & 0x0400) src++;
    if (count) count--;
    i186_periph_write(&b->periph, base, (uint16_t)src);
    i186_periph_write(&b->periph, base + 1, (uint16_t)(src >> 16));
    i186_periph_write(&b->periph, base + 4, count);
}

static void sound_out(void *ctx, uint16_t port, uint8_t value) {
    leland_t *b = (leland_t *)ctx;
    unsigned ch = (port >> 1) & 7;
    if ((port & 0xff00) == 0xff00) {
        periph_byte(b, port, 1, &value);
        return;
    }
    if (port & 1) b->dac_vol[ch] = value;
    else b->dac[ch] = value;
}

static int tile_pixel(const leland_t *b, int tile, int x, int y) {
    uint32_t plane = GFX_BYTES / 3;
    uint32_t off = (uint32_t)tile * 8u + (uint32_t)y;
    int bit = x & 7;
    int pen = 0;
    int p;
    if (!b->gfx) return 0;
    /* MAME's layout: pixel x is bit 7-x of the row byte, and the first
       plane (the first third of the ROM region) is the top bit of the pen. */
    for (p = 0; p < 3; p++) {
        uint32_t at = p * plane + off;
        uint8_t byte = at < GFX_BYTES ? b->gfx[at] : 0;
        if (byte & (0x80u >> bit)) pen |= 4 >> p;
    }
    return pen;
}

static int tile_at(const leland_t *b, int col, int row, int *color) {
    uint32_t index = (uint32_t)(col & 0xff) | ((uint32_t)(row & 0x1f) << 8) |
                     ((uint32_t)(row & 0xe0) << 9);
    uint32_t prom_bank = (uint32_t)((b->gfxbank & 0x08) ? 0x2000 : 0);
    uint32_t at = prom_bank | index;
    uint8_t prom = (b->prom && at < PROM_BYTES) ? b->prom[at] : 0;
    int char_bank = ((b->gfxbank >> 4) & 3) << 10;
    int tile = prom | (int)((index >> 7) & 0x300) | char_bank;
    *color = prom >> 5;
    return tile;
}

void leland_render(leland_t *b) {
    int y, x;
    for (y = 0; y < LELAND_H; y++) {
        const uint8_t *fg = b->vram + ((y & 255) << 8);
        for (x = 0; x < LELAND_W; x++) {
            int sx = (x + (b->xscroll & 0x7ff)) & 0x7ff;
            int sy = (y + (b->yscroll & 0x7ff)) & 0x7ff;
            int color = 0;
            int tile = tile_at(b, sx >> 3, sy >> 3, &color);
            int pix = tile_pixel(b, tile, sx & 7, sy & 7);
            int pen = ((color & 7) << 3) | (pix & 7);
            uint8_t nib = (x & 1) ? (fg[x >> 1] & 0x0f) : (fg[x >> 1] >> 4);
            pen = (pen & 0x3f) | (nib << 6);
            b->pixels[y * LELAND_W + x] = bgr233(b->palette[pen & 1023]);
        }
    }
}

static void flush_vram(leland_t *b) {
    if (!b->pending_vram) return;
    vram_write(b, 0, b->pending_off, b->pending_data);
    b->pending_vram = 0;
}

static void step_pair(leland_t *b, int *mt) {
    int hold = b->master.irq;
    flush_vram(b);
    *mt += z80_step(&b->master);
    if (hold) b->master.irq = 0;
    if (!b->slave_reset) z80_step(&b->slave);
}

void leland_run(leland_t *b, int master_tstates) {
    int t = 0;
    int line_t = 0;
    apply_controls(b);
    while (t < master_tstates) {
        int dt = 0;
        step_pair(b, &dt);
        if (dt < 1) dt = 4;
        t += dt;
        line_t += dt;
        if (!b->sound_reset) {
            uint16_t before = i186_periph_read(&b->periph, I186_INT_STATUS);
            i186_step(&b->sound);
            if ((t & 63) == 0) {
                i186_periph_tick(&b->periph, 0);
                i186_periph_tick(&b->periph, 2);
                if ((i186_periph_read(&b->periph, I186_INT_STATUS) & 1) && !(before & 1))
                    i186_request(&b->sound, 0x08);
                dma_step(b, 0);
                dma_step(b, 1);
            }
        }
        if (line_t >= 355) {
            line_t -= 355;
            if (b->scanline < 255) b->scanline++;
            b->vblank = b->scanline >= 240;
            /* IRQ on VA10: every 16 lines starting at line 8. */
            if (b->scanline >= 8 && ((b->scanline - 8) % 16) == 0) {
                b->master.irq = 1;
                b->irq_total++;
            }
            if (b->scanline == 240 && (input_port(b, 1) & 0x0e) != 0x0e)
                b->master.nmi = 1;
        }
    }
}

static void render_audio(leland_t *b);

void leland_frame(leland_t *b) {
    b->scanline = 0;
    b->vblank = 0;
    leland_run(b, Z80_FRAME);
    leland_render(b);
    render_audio(b);
}

static void render_audio(leland_t *b) {
    int s;
    b->audio_n = 334;
    b->audio_r = 0;
    for (s = 0; s < b->audio_n; s++) {
        int mix = ay8910_tick(&b->ay[0], 76) + ay8910_tick(&b->ay[1], 76);
        int i;
        for (i = 0; i < 8; i++)
            if (b->dac_vol[i])
                mix += ((int)b->dac[i] - 128) * (int)b->dac_vol[i] / 16;
        if (!(b->dac_control & 1) && b->vram[0xa0]) mix += ((int)b->vram[0xa0] - 128) * 8;
        if (!(b->dac_control & 2) && b->vram[0xa1]) mix += ((int)b->vram[0xa1] - 128) * 8;
        if (mix > 32767) mix = 32767;
        if (mix < -32768) mix = -32768;
        b->audio[s] = (int16_t)mix;
    }
}

void leland_mix(const leland_t *b, int16_t *dst, int n) {
    int s;
    leland_t *m = (leland_t *)b;
    for (s = 0; s < n; s++) {
        if (m->audio_r < m->audio_n) dst[s] = m->audio[m->audio_r++];
        else dst[s] = m->audio_n ? m->audio[m->audio_n - 1] : 0;
    }
}

leland_t *leland_create(leland_machine machine) {
    leland_t *b = (leland_t *)calloc(1, sizeof(*b));
    if (!b) return NULL;
    b->profile = *profile_of(machine);
    b->master_rom = (uint8_t *)malloc(MASTER_BYTES);
    b->slave_rom = (uint8_t *)malloc(SLAVE_BYTES_MAX);
    b->audio_rom = (uint8_t *)malloc(AUDIO_BYTES);
    b->gfx = (uint8_t *)malloc(GFX_BYTES);
    b->prom = (uint8_t *)malloc(PROM_BYTES);
    b->battery = (uint8_t *)calloc(1, BATTERY_BYTES);
    b->main_ram = (uint8_t *)calloc(1, MAIN_RAM);
    b->slave_ram = (uint8_t *)calloc(1, SLAVE_RAM);
    b->sound_ram = (uint8_t *)calloc(1, SOUND_RAM);
    b->vram = (uint8_t *)calloc(1, VRAM_BYTES);
    b->pixels = (uint32_t *)calloc((size_t)LELAND_W * LELAND_H, sizeof(uint32_t));
    if (!b->master_rom || !b->slave_rom || !b->audio_rom || !b->gfx || !b->prom ||
        !b->battery || !b->main_ram || !b->slave_ram || !b->sound_ram || !b->vram ||
        !b->pixels) {
        leland_destroy(b);
        return NULL;
    }
    memset(b->master_rom, 0xff, MASTER_BYTES);
    memset(b->slave_rom, 0xff, SLAVE_BYTES_MAX);
    memset(b->audio_rom, 0xff, AUDIO_BYTES);
    memset(b->gfx, 0x00, GFX_BYTES);
    memset(b->prom, 0x00, PROM_BYTES);
    b->master_bus.read = master_program_r;
    b->master_bus.write = master_program_w;
    b->master_bus.in = master_in;
    b->master_bus.out = master_out;
    b->master_bus.ctx = b;
    b->slave_bus.read = slave_program_r;
    b->slave_bus.write = slave_program_w;
    b->slave_bus.in = slave_in;
    b->slave_bus.out = slave_out;
    b->slave_bus.ctx = b;
    b->sound_bus.read = sound_read;
    b->sound_bus.write = sound_write;
    b->sound_bus.in = sound_in;
    b->sound_bus.out = sound_out;
    b->sound_bus.ctx = b;
    b->sound_reset = 1;
    b->master_bank = 0;
    bank_update(b);
    b->slave_bank = 0x10000;
    ay8910_init(&b->ay[0]);
    ay8910_init(&b->ay[1]);
    ee93_default_offroad(&b->eeprom);
    i186_periph_reset(&b->periph);
    b->analog_result = 0xff;
    leland_reset(b);
    return b;
}

void leland_destroy(leland_t *b) {
    if (!b) return;
    free(b->master_rom);
    free(b->slave_rom);
    free(b->audio_rom);
    free(b->gfx);
    free(b->prom);
    free(b->battery);
    free(b->main_ram);
    free(b->slave_ram);
    free(b->sound_ram);
    free(b->vram);
    free(b->pixels);
    free(b);
}

void leland_reset(leland_t *b) {
    z80_reset(&b->master);
    z80_reset(&b->slave);
    b->master.bus = &b->master_bus;
    b->slave.bus = &b->slave_bus;
    i186_reset(&b->sound);
    b->sound.bus = &b->sound_bus;
    b->sound_reset = 1;
    b->palette_on = 0;
    b->scanline = 0;
    b->vblank = 0;
    b->slave_reset = 0;
    b->analog_result = 0xff;
    b->pending_vram = 0;
    b->int_level[0] = b->int_level[1] = 0;
    b->master_bank = (b->master_bank & ~7u);
    bank_update(b);
}

static uint8_t *region_ptr(leland_t *b, const char *name, uint32_t *cap) {
    if (strcmp(name, "master") == 0) { *cap = MASTER_BYTES; return b->master_rom; }
    if (strcmp(name, "slave") == 0) { *cap = b->profile.slave_bytes; return b->slave_rom; }
    if (strcmp(name, "audiocpu") == 0) { *cap = AUDIO_BYTES; return b->audio_rom; }
    if (strcmp(name, "bg_gfx") == 0) { *cap = GFX_BYTES; return b->gfx; }
    if (strcmp(name, "bg_prom") == 0) { *cap = PROM_BYTES; return b->prom; }
    return NULL;
}

int leland_load_region(leland_t *b, const char *name, const uint8_t *data, size_t size) {
    return leland_load_bytes(b, name, 0, data, size, 0);
}

int leland_load_bytes(leland_t *b, const char *region, uint32_t offset,
                      const uint8_t *data, size_t size, int odd) {
    uint32_t cap = 0;
    uint8_t *dst = region_ptr(b, region, &cap);
    size_t i;
    if (!dst) return -1;
    if (!odd) {
        if ((uint64_t)offset + size > cap) return -1;
        memcpy(dst + offset, data, size);
    } else {
        for (i = 0; i < size; i++) {
            uint32_t at = offset + (uint32_t)(i * 2);
            if (at >= cap) return -1;
            dst[at] = data[i];
        }
    }
    b->loaded = 0;
    return 0;
}

static void rotate_region(uint8_t *ram, uint32_t bytes) {
    uint32_t start = 0x10000;
    uint8_t temp[0x2000];
    if (bytes < start + 0x8000) return;
    while (start + 0x8000 <= bytes) {
        memcpy(temp, ram + start, 0x2000);
        memmove(ram + start, ram + start + 0x2000, 0x6000);
        memcpy(ram + start + 0x6000, temp, 0x2000);
        start += 0x8000;
    }
}

void leland_finish_load(leland_t *b) {
    rotate_region(b->master_rom, MASTER_BYTES);
    rotate_region(b->slave_rom, b->profile.slave_bytes);
    rotate_region(b->slave_rom, b->profile.slave_bytes);
    b->loaded = 1;
}

void leland_set_controls(leland_t *b, const leland_controls *controls) {
    if (controls) b->controls = *controls;
}

const uint32_t *leland_pixels(const leland_t *b) { return b->pixels; }
int leland_machine_players(const leland_t *b) { return b->profile.players; }
leland_machine leland_machine_id(const leland_t *b) { return b->profile.id; }

static const leland_rom offroad_roms[] = {
    {"master", "03-22121-04.u58t", 0, 0x00000, 0x10000, 0},
    {"master", "03-22122-03.u59t", 0, 0x10000, 0x10000, 0},
    {"master", "03-22120-01.u57t", 0, 0x20000, 0x10000, 0},
    {"master", "03-22119-02.u56t", 0, 0x30000, 0x10000, 0},
    {"slave", "03-22100-02.u3", 0, 0x00000, 0x02000, 0},
    {"slave", "03-22108-02.u4t", 0, 0x30000, 0x10000, 0},
    {"slave", "03-22109-02.u5t", 0, 0x40000, 0x10000, 0},
    {"slave", "03-22110-02.u6t", 0, 0x50000, 0x10000, 0},
    {"slave", "03-22111-01.u7t", 0, 0x60000, 0x10000, 0},
    {"slave", "03-22112-01.u8t", 0, 0x70000, 0x10000, 0},
    {"audiocpu", "03-22116-03.u25t", 0, 0x040001, 0x10000, 1},
    {"audiocpu", "03-22113-03.u13t", 0, 0x040000, 0x10000, 1},
    {"audiocpu", "03-22117-03.u26t", 0, 0x060001, 0x10000, 1},
    {"audiocpu", "03-22114-03.u14t", 0, 0x060000, 0x10000, 1},
    {"audiocpu", "03-22118-03.u27t", 0, 0x0e0001, 0x10000, 1},
    {"audiocpu", "03-22115-03.u15t", 0, 0x0e0000, 0x10000, 1},
    {"bg_gfx", "03-22105-02.u93", 0, 0x00000, 0x08000, 0},
    {"bg_gfx", "03-22106-02.u94", 0, 0x08000, 0x08000, 0},
    {"bg_gfx", "03-22107-02.u95", 0, 0x10000, 0x08000, 0},
    {"bg_prom", "03-22104-01.u92", 0, 0x04000, 0x4000, 0},
    {"bg_prom", "03-22102-01.u69", 0, 0x08000, 0x4000, 0},
    {"bg_prom", "03-22103-02.u90", 0, 0x14000, 0x4000, 0},
    {"bg_prom", "03-22101-02.u67", 0, 0x18000, 0x4000, 0}
};

static const leland_rom offroadt_roms[] = {
    {"master", "03-25016-", 1, 0x00000, 0x10000, 0},
    {"master", "03-25017-", 1, 0x10000, 0x10000, 0},
    {"master", "03-22120-01.u57t", 0, 0x20000, 0x10000, 0},
    {"master", "03-25015-01.u56t", 0, 0x30000, 0x10000, 0},
    {"slave", "03-25000-01.u3", 0, 0x00000, 0x02000, 0},
    {"slave", "03-25001-01.u2t", 0, 0x10000, 0x10000, 0},
    {"slave", "03-25002-01.u3t", 0, 0x20000, 0x10000, 0},
    {"slave", "03-25003-01.u4t", 0, 0x30000, 0x10000, 0},
    {"slave", "03-25004-01.u5t", 0, 0x40000, 0x10000, 0},
    {"slave", "03-25005-01.u6t", 0, 0x50000, 0x10000, 0},
    {"slave", "03-25006-01.u7t", 0, 0x60000, 0x10000, 0},
    {"slave", "03-25007-01.u8t", 0, 0x70000, 0x10000, 0},
    {"audiocpu", "03-25021-01.u25t", 0, 0x040001, 0x10000, 1},
    {"audiocpu", "03-25018-01.u13t", 0, 0x040000, 0x10000, 1},
    {"audiocpu", "03-25022-01.u26t", 0, 0x060001, 0x10000, 1},
    {"audiocpu", "03-25019-01.u14t", 0, 0x060000, 0x10000, 1},
    {"audiocpu", "03-25023-01.u27t", 0, 0x0e0001, 0x10000, 1},
    {"audiocpu", "03-25020-01.u15t", 0, 0x0e0000, 0x10000, 1},
    {"bg_gfx", "03-25012-01.u93", 0, 0x00000, 0x08000, 0},
    {"bg_gfx", "03-25013-01.u94", 0, 0x08000, 0x08000, 0},
    {"bg_gfx", "03-25014-01.u95", 0, 0x10000, 0x08000, 0},
    {"bg_prom", "03-25011-01.u92", 0, 0x04000, 0x4000, 0},
    {"bg_prom", "03-25009-01.u69", 0, 0x08000, 0x4000, 0},
    {"bg_prom", "03-25010-01.u90", 0, 0x14000, 0x4000, 0},
    {"bg_prom", "03-25008-01.u67", 0, 0x18000, 0x4000, 0}
};

static const leland_rom offroadt2p_roms[] = {
    {"master", "03-27000-", 1, 0x00000, 0x10000, 0},
    {"master", "03-27001-", 1, 0x10000, 0x10000, 0},
    {"master", "03-22120-01.u57t", 0, 0x20000, 0x10000, 0},
    {"master", "03-25015-01.u56t", 0, 0x30000, 0x10000, 0},
    {"slave", "03-25000-01.u3", 0, 0x00000, 0x02000, 0},
    {"slave", "03-25001-01.u2t", 0, 0x10000, 0x10000, 0},
    {"slave", "03-25002-01.u3t", 0, 0x20000, 0x10000, 0},
    {"slave", "03-25003-01.u4t", 0, 0x30000, 0x10000, 0},
    {"slave", "03-25004-01.u5t", 0, 0x40000, 0x10000, 0},
    {"slave", "03-25005-01.u6t", 0, 0x50000, 0x10000, 0},
    {"slave", "03-25006-01.u7t", 0, 0x60000, 0x10000, 0},
    {"slave", "03-25007-01.u8t", 0, 0x70000, 0x10000, 0},
    {"audiocpu", "03-25021-01.u25t", 0, 0x040001, 0x10000, 1},
    {"audiocpu", "03-25018-01.u13t", 0, 0x040000, 0x10000, 1},
    {"audiocpu", "03-25022-01.u26t", 0, 0x060001, 0x10000, 1},
    {"audiocpu", "03-25019-01.u14t", 0, 0x060000, 0x10000, 1},
    {"audiocpu", "03-25023-01.u27t", 0, 0x0e0001, 0x10000, 1},
    {"audiocpu", "03-25020-01.u15t", 0, 0x0e0000, 0x10000, 1},
    {"bg_gfx", "03-25012-01.u93", 0, 0x00000, 0x08000, 0},
    {"bg_gfx", "03-25013-01.u94", 0, 0x08000, 0x08000, 0},
    {"bg_gfx", "03-25014-01.u95", 0, 0x10000, 0x08000, 0},
    {"bg_prom", "03-25011-01.u92", 0, 0x04000, 0x4000, 0},
    {"bg_prom", "03-25009-01.u69", 0, 0x08000, 0x4000, 0},
    {"bg_prom", "03-25010-01.u90", 0, 0x14000, 0x4000, 0},
    {"bg_prom", "03-25008-01.u67", 0, 0x18000, 0x4000, 0}
};

const leland_rom *leland_roms(leland_machine machine, int *count) {
    if (machine == LELAND_OFFROADT) {
        *count = (int)(sizeof offroadt_roms / sizeof offroadt_roms[0]);
        return offroadt_roms;
    }
    if (machine == LELAND_OFFROADT2P) {
        *count = (int)(sizeof offroadt2p_roms / sizeof offroadt2p_roms[0]);
        return offroadt2p_roms;
    }
    *count = (int)(sizeof offroad_roms / sizeof offroad_roms[0]);
    return offroad_roms;
}

uint32_t leland_region_size(leland_machine machine, const char *name) {
    const leland_profile *p = profile_of(machine);
    if (strcmp(name, "master") == 0) return MASTER_BYTES;
    if (strcmp(name, "slave") == 0) return p->slave_bytes;
    if (strcmp(name, "audiocpu") == 0) return AUDIO_BYTES;
    if (strcmp(name, "bg_gfx") == 0) return GFX_BYTES;
    if (strcmp(name, "bg_prom") == 0) return PROM_BYTES;
    return 0;
}

static void put_u32(FILE *out, uint32_t v) {
    uint8_t b[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)};
    fwrite(b, 1, 4, out);
}

static int get_u32(FILE *in, uint32_t *v) {
    uint8_t b[4];
    if (fread(b, 1, 4, in) != 4) return -1;
    *v = (uint32_t)b[0] | ((uint32_t)b[1] << 8) | ((uint32_t)b[2] << 16) | ((uint32_t)b[3] << 24);
    return 0;
}

void leland_load_eeprom(leland_t *b, const uint8_t *be, size_t n) {
    if (!b || !be) return;
    ee93_load_be(&b->eeprom, be, n);
}

void leland_log_clear(leland_t *b) {
    if (!b) return;
    b->log_len = 0;
    b->logmsg[0] = 0;
}

void leland_log(leland_t *b, const char *line) {
    size_t n;
    size_t room;
    if (!b || !line) return;
    n = strlen(line);
    room = sizeof b->logmsg - (size_t)b->log_len - 1;
    if (n > room) n = room;
    if (!n) return;
    memcpy(b->logmsg + b->log_len, line, n);
    b->log_len += (int)n;
    b->logmsg[b->log_len] = 0;
}

const char *leland_load_log(const leland_t *b) { return b ? b->logmsg : ""; }

uint8_t leland_peek_main(const leland_t *b, uint16_t offset) {
    if (!b || offset >= MAIN_RAM) return 0;
    return b->main_ram[offset];
}

void leland_read_cpu(const leland_t *b, leland_cpu_state *out) {
    int i;
    uint32_t first;
    memset(out, 0, sizeof *out);
    if (!b) return;
    out->master_pc = b->master.pc;
    out->slave_pc = b->slave.pc;
    out->master_iff = b->master.iff1;
    out->sound_cs = b->sound.cs;
    out->sound_ip = b->sound.ip;
    out->sound_halted = b->sound.halted;
    out->irqs = b->irq_total;
    first = b->pixels ? b->pixels[0] : 0;
    out->blank = 1;
    if (b->pixels) {
        for (i = 0; i < LELAND_W * LELAND_H; i++)
            if (b->pixels[i] != first) {
                out->blank = 0;
                break;
            }
    }
}

int leland_emit_master(const leland_t *b, FILE *out, size_t bytes) {
    if (!b || !out) return -1;
    if (bytes > 64) bytes = 64;
    return z80_emit_c(b->master_rom, bytes, 0, out);
}

int leland_write_gamebin(const leland_t *b, FILE *out) {
    static const char *names[] = {"master", "slave", "audiocpu", "bg_gfx", "bg_prom"};
    int i;
    if (fwrite("APG1", 1, 4, out) != 4) return -1;
    put_u32(out, (uint32_t)b->profile.id);
    put_u32(out, 5);
    for (i = 0; i < 5; i++) {
        uint32_t cap = 0;
        uint8_t *src = region_ptr((leland_t *)b, names[i], &cap);
        char name[16];
        memset(name, 0, sizeof name);
        memcpy(name, names[i], strlen(names[i]));
        if (fwrite(name, 1, 16, out) != 16) return -1;
        put_u32(out, cap);
        if (fwrite(src, 1, cap, out) != cap) return -1;
    }
    return 0;
}

int leland_read_gamebin(leland_t *b, FILE *in) {
    char magic[4];
    uint32_t id = 0, n = 0, i;
    if (fread(magic, 1, 4, in) != 4 || memcmp(magic, "APG1", 4) != 0) return -1;
    if (get_u32(in, &id) || get_u32(in, &n)) return -1;
    if (id != (uint32_t)b->profile.id || n != 5) return -1;
    for (i = 0; i < n; i++) {
        char name[16];
        uint32_t size = 0, cap = 0;
        uint8_t *dst;
        if (fread(name, 1, 16, in) != 16) return -1;
        name[15] = 0;
        if (get_u32(in, &size)) return -1;
        dst = region_ptr(b, name, &cap);
        if (!dst || size != cap) return -1;
        if (fread(dst, 1, size, in) != size) return -1;
    }
    b->loaded = 1;
    return 0;
}
