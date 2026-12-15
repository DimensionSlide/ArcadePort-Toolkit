#include "arcadeport/boards/leland_sound.h"

#include <string.h>

void leland_sound_reset(leland_sound *sound) {
    memset(sound, 0, sizeof(*sound));
    i186_periph_reset(&sound->periph);
}

void leland_sound_z80_command_lo(leland_sound *sound, uint8_t value) {
    sound->command = (uint16_t)((sound->command & 0xff00) | value);
}

void leland_sound_z80_command_hi(leland_sound *sound, uint8_t value) {
    sound->command = (uint16_t)((sound->command & 0x00ff) | ((uint16_t)value << 8));
}

uint8_t leland_sound_z80_response(const leland_sound *sound) { return sound->response; }

void leland_sound_set_response(leland_sound *sound, uint8_t value) { sound->response = value; }

void leland_sound_dac_w(leland_sound *sound, int channel, uint8_t sample) {
    if (channel < 0 || channel >= LELAND_SOUND_DACS) return;
    sound->dac[channel] = sample;
}

void leland_sound_dac_volume_w(leland_sound *sound, int channel, uint8_t volume) {
    if (channel < 0 || channel >= LELAND_SOUND_DACS) return;
    sound->dac_volume[channel] = volume;
}
